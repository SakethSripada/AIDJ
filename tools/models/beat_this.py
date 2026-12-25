#!/usr/bin/env python3
"""Makes the ONNX file that Spritz DJ finds beats with from Beat This! by Foscarin, Schlüter and Widmer (MIT, code
and weights): the small model with the seed 1.

    git clone https://github.com/CPJKU/beat_this
    git -C beat_this checkout b95c8ab0c58c2d9fcfd40508ae8dffbc05ac4f5c
    curl -LO https://raw.githubusercontent.com/danigb/beat-this-rs/1ae768e78f1ad83b0ed3886241dc29ffde853c40/models/beat_this_small.onnx
    pip install torch einops rotary-embedding-torch onnx onnxruntime
    python beat_this.py beat_this beat_this_small.onnx beat_this_small1.onnx

The authors keep their weights on a server of their university. These come from a conversion of them that
somebody else published on GitHub. Putting them back into the network of the authors shows that they are
complete and in place, and then it is exported again:

    mel       batch, frames, 128    50 frames a second, as in beat_this/preprocessing.py
    beat      batch, frames         before the sigmoid
    downbeat  batch, frames
"""

import argparse
import hashlib
import re
import sys

import numpy
import onnx
import onnxruntime
import torch
from onnx import numpy_helper

SOURCE = "a5f8d39d989f31859454ba27afe61c5317ca95e4d9373e6853e5361b8937172f"


def exported_weights(path):
    """The weights by their names in the network, those of linear layers in the order of their use, and those
    of convolutions."""
    graph = onnx.load(path).graph
    named = {re.sub(r"^model\.", "", tensor.name): numpy_helper.to_array(tensor) for tensor in graph.initializer}
    used = dict.fromkeys(name for node in graph.node for name in node.input if name.startswith("onnx::MatMul"))
    convolutions = [
        [named[re.sub(r"^model\.", "", name)] for name in node.input[1:]] for node in graph.node if node.op_type == "Conv"
    ]
    return named, [named[name].T for name in used], convolutions


def linear_layers(model):
    """The names of their weights, in the order of their use."""
    names = {module: name + ".weight" for name, module in model.named_modules()}
    order = []
    hooks = [
        module.register_forward_hook(lambda used, *_: order.append(names[used]))
        for module in model.modules()
        if isinstance(module, torch.nn.Linear)
    ]
    with torch.no_grad():
        model(torch.zeros(1, 100, 128))
    for hook in hooks:
        hook.remove()
    return list(dict.fromkeys(order))


def restore(model, path):
    named, linear, convolutions = exported_weights(path)
    expected = model.state_dict()
    weights = {}

    for name, value in expected.items():
        if name in named and named[name].shape == tuple(value.shape):
            weights[name] = named[name]
        elif name.endswith("num_batches_tracked") or "rotary" in name or "freqs" in name:
            weights[name] = value.numpy()

    # The conversion merged each batch normalization in the front end into the convolution before it. Here it
    # stays there, and the normalization only adds the bias.
    pairs = [("frontend.stem.conv2d", "frontend.stem.bn2d")]
    pairs += [(f"frontend.blocks.{block}.conv2d", f"frontend.blocks.{block}.norm") for block in range(3)]
    for (convolution, norm), (kernel, bias) in zip(pairs, convolutions, strict=True):
        weights[convolution + ".weight"] = kernel
        weights[norm + ".bias"] = bias
        weights[norm + ".weight"] = numpy.ones_like(bias)
        weights[norm + ".running_mean"] = numpy.zeros_like(bias)
        weights[norm + ".running_var"] = numpy.full_like(bias, 1 - 1e-5)

    # Linear layers lost their names, but are still used in the same order.
    lost = [name for name in linear_layers(model) if name not in weights]
    weights.update(zip(lost, linear, strict=True))
    model.load_state_dict({name: torch.from_numpy(numpy.array(value)) for name, value in weights.items()})


class BothOutputs(torch.nn.Module):
    def __init__(self, model):
        super().__init__()
        self.model = model

    def forward(self, mel):
        result = self.model(mel)
        return result["beat"], result["downbeat"]


def main():
    arguments = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    arguments.add_argument("repository")
    arguments.add_argument("weights")
    arguments.add_argument("output")
    options = arguments.parse_args()

    with open(options.weights, "rb") as file:
        found = hashlib.sha256(file.read()).hexdigest()
    if found != SOURCE:
        raise SystemExit(f"{options.weights} is not the file this was written for: its SHA-256 is {found}")

    # Without the folder of this script, as it has the same name as the package.
    sys.path[:] = [options.repository] + sys.path[1:]
    from beat_this.model.beat_tracker import BeatThis

    model = BeatThis(transformer_dim=128).eval()
    restore(model, options.weights)
    network = BothOutputs(model).eval()

    torch.manual_seed(0)
    mel = 3 * torch.rand(1, 1500, 128)
    with torch.no_grad():
        expected = [output.numpy() for output in network(mel)]
        torch.onnx.export(
            network,
            (mel,),
            options.output,
            input_names=["mel"],
            output_names=["beat", "downbeat"],
            dynamic_axes={name: {0: "batch", 1: "frames"} for name in ("mel", "beat", "downbeat")},
            opset_version=17,
            dynamo=False,
        )

    onnx.checker.check_model(options.output)
    original, ours = (
        onnxruntime.InferenceSession(path, providers=["CPUExecutionProvider"]) for path in (options.weights, options.output)
    )
    name = original.get_inputs()[0].name
    actual = ours.run(None, {"mel": mel.numpy()})
    published = original.run(None, {name: mel.numpy()})
    worst = max(float(numpy.abs(a - b).max()) for other in (expected, published) for a, b in zip(actual, other))
    if worst > 1e-3:
        raise SystemExit(f"The converted model differs from the original by {worst:.2e}")

    with open(options.output, "rb") as file:
        print(options.output, hashlib.sha256(file.read()).hexdigest(), f"largest difference {worst:.1e}")


if __name__ == "__main__":
    main()
