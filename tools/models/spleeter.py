#!/usr/bin/env python3
"""Converts Deezer's Spleeter with four stems into the ONNX files that Spritz DJ separates tracks with.

    curl -LO https://github.com/deezer/spleeter/releases/download/v1.4.0/4stems.tar.gz
    mkdir 4stems && tar xf 4stems.tar.gz -C 4stems
    pip install tensorflow-cpu torch onnx onnxruntime
    python spleeter.py 4stems output-folder

There is one network for each stem, so there is one file for each. All of them hear the same thing:

    mix     chunks, 2, 512, 1024    magnitudes of left and right in 512 frames, up to 11 kHz
    stem    chunks, 2, 512, 1024    what the network believes the stem has of it

from Fourier transforms of 4096 samples under a Hann window, 1024 apart, at 44.1 kHz."""

import argparse
import hashlib
import os
import pathlib

os.environ["CUDA_VISIBLE_DEVICES"] = ""
os.environ["TF_CPP_MIN_LOG_LEVEL"] = "3"

import numpy
import onnx
import onnxruntime
import tensorflow
import torch
import torch.nn.functional as functional
from torch import nn

from halves import store_as_halves

# In the order in which the checkpoint numbers their layers.
STEMS = ["vocals", "drums", "bass", "melody"]
THEIR_NAMES = {"melody": "other"}
DOWN = [2, 16, 32, 64, 128, 256, 512]
UP = [512, 256, 128, 64, 32, 16, 1]


class UNet(nn.Module):
    def __init__(self):
        super().__init__()
        self.down = nn.ModuleList(nn.Conv2d(a, b, 5, 2) for a, b in zip(DOWN, DOWN[1:]))
        self.down_norms = nn.ModuleList(nn.BatchNorm2d(b, eps=1e-3) for b in DOWN[1:6])
        # From the second on, each also hears the layer of the same size on the way down.
        self.up = nn.ModuleList(nn.ConvTranspose2d(a if i == 0 else 2 * a, b, 5, 2) for i, (a, b) in enumerate(zip(UP, UP[1:])))
        self.up_norms = nn.ModuleList(nn.BatchNorm2d(b, eps=1e-3) for b in UP[1:])
        self.last = nn.Conv2d(1, 2, 4, dilation=2, padding=3)

    def forward(self, mix):
        x, skipped = mix, []
        for i, layer in enumerate(self.down):
            x = layer(functional.pad(x, (1, 2, 1, 2)))
            if i < 5:
                skipped.append(x)
                x = functional.elu(self.down_norms[i](x))
        for i, layer in enumerate(self.up):
            if i > 0:
                x = torch.cat([skipped[5 - i], x], 1)
            x = self.up_norms[i](functional.elu(layer(x)[:, :, 1:-2, 1:-2]))
        return torch.sigmoid(self.last(x)) * mix


def load(checkpoint, index):
    reader = tensorflow.train.load_checkpoint(checkpoint)

    def values(kind, number, part):
        name = kind if number == 0 else f"{kind}_{number}"
        return torch.from_numpy(reader.get_tensor(f"{name}/{part}"))

    def copy_kernel(layer, kind, number):
        layer.weight.copy_(values(kind, number, "kernel").permute(3, 2, 0, 1))
        layer.bias.copy_(values(kind, number, "bias"))

    def copy_norm(layer, number):
        for ours, theirs in (
            ("weight", "gamma"),
            ("bias", "beta"),
            ("running_mean", "moving_mean"),
            ("running_var", "moving_variance"),
        ):
            getattr(layer, ours).copy_(values("batch_normalization", number, theirs))

    network = UNet().eval()
    with torch.no_grad():
        for i in range(6):
            copy_kernel(network.down[i], "conv2d", 7 * index + i)
            copy_kernel(network.up[i], "conv2d_transpose", 6 * index + i)
            copy_norm(network.up_norms[i], 12 * index + 6 + i)
        for i in range(5):
            copy_norm(network.down_norms[i], 12 * index + i)
        copy_kernel(network.last, "conv2d", 7 * index + 6)
    return network


def original(checkpoint, mix):
    """What Spleeter's own graph makes of the same magnitudes."""
    v1 = tensorflow.compat.v1
    with v1.Session(graph=tensorflow.Graph()) as session:
        saver = v1.train.import_meta_graph(checkpoint + ".meta", clear_devices=True)
        saver.restore(session, checkpoint)
        graph = session.graph
        outputs = [graph.get_tensor_by_name(f"{THEIR_NAMES.get(stem, stem)}_spectrogram/mul:0") for stem in STEMS]
        entry = next(t for t in outputs[0].op.inputs if "igmoid" not in t.name)
        feed = {entry: mix.transpose(0, 2, 3, 1)}
        for operation in graph.get_operations():
            if operation.type.startswith("Placeholder") and "learning" in operation.name:
                feed[operation.outputs[0]] = False
        return [result.transpose(0, 3, 1, 2) for result in session.run(outputs, feed)]


def main():
    arguments = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    arguments.add_argument("checkpoint", help="the folder with Spleeter's files")
    arguments.add_argument("output")
    options = arguments.parse_args()

    checkpoint = tensorflow.train.latest_checkpoint(options.checkpoint) or options.checkpoint + "/model"
    folder = pathlib.Path(options.output)
    folder.mkdir(parents=True, exist_ok=True)
    noise = numpy.abs(numpy.random.default_rng(0).normal(size=(1, 2, 512, 1024))).astype("f4")
    noise *= numpy.linspace(30, 0.1, 1024, dtype="f4")
    expected = original(checkpoint, noise)

    for index, stem in enumerate(STEMS):
        path = folder / f"spleeter-{stem}.onnx"
        torch.onnx.export(
            load(checkpoint, index),
            (torch.from_numpy(noise),),
            str(path),
            input_names=["mix"],
            output_names=["stem"],
            dynamic_axes={"mix": {0: "chunks"}, "stem": {0: "chunks"}},
            opset_version=17,
            dynamo=False,
        )
        onnx.save(store_as_halves(onnx.load(path)), path)
        session = onnxruntime.InferenceSession(str(path), providers=["CPUExecutionProvider"])
        difference = float(numpy.abs(session.run(None, {"mix": noise})[0] - expected[index]).max() / expected[index].max())
        if difference > 0.01:
            raise SystemExit(f"{path} differs from Spleeter by {difference:.2e}")
        print(path, path.stat().st_size, hashlib.sha256(path.read_bytes()).hexdigest(), f"largest difference {difference:.1e}")


if __name__ == "__main__":
    main()
