#!/usr/bin/env python3
"""Converts Hybrid Transformer Demucs into the ONNX file that Spritz DJ separates tracks with.

The weights have no license that allows passing them on (see the README of github.com/adefossez/demucs), so
Spritz DJ doesn't come with them, and whoever uses them does so on their own account.

    pip install torch demucs onnx onnxruntime
    python htdemucs.py 955717e8-8726e21a.th htdemucs.onnx

The Fourier transforms are left to the program:

    mix       1, 2, 343980          7.8 s of sound at 44.1 kHz
    spectrum  1, 4, 2048, 336       of the same: left real, left imaginary, right real, right imaginary
    waves     1, 4, 2, 343980       drums, bass, other, vocals; one half of the result
    spectra   1, 4, 4, 2048, 336    the other half, laid out like the spectrum
"""

import argparse
import hashlib

import numpy
import onnx
import onnxruntime
import torch
from demucs.states import load_model

# Checked before loading: the file is a pickle, which can contain code.
WEIGHTS = "8726e21a993978c7ba086d3872e7608d7d5bfca646ca4aca459ffda844faa8b4"


class WithoutTransforms(torch.nn.Module):
    """Demucs calls these four methods around its network. Here they hand its spectra in and out."""

    def __init__(self, model):
        super().__init__()
        self.model = model
        model._spec = lambda mix: None
        model._magnitude = lambda _: self.spectrum
        model._mask = lambda _, spectra: spectra
        model._ispec = self.keep

    def keep(self, spectra, length):
        self.spectra = spectra
        return torch.zeros(1)

    def forward(self, mix, spectrum):
        self.spectrum = spectrum
        waves = self.model(mix)
        return waves, self.spectra


def main():
    arguments = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    arguments.add_argument("weights")
    arguments.add_argument("output")
    options = arguments.parse_args()

    with open(options.weights, "rb") as file:
        found = hashlib.sha256(file.read()).hexdigest()
    if found != WEIGHTS:
        raise SystemExit(f"{options.weights} is not the file this was written for: its SHA-256 is {found}")

    model = load_model(torch.load(options.weights, map_location="cpu", weights_only=False)).eval()
    torch.backends.mha.set_fastpath_enabled(False)
    network = WithoutTransforms(model)
    length = int(model.segment * model.samplerate)
    torch.manual_seed(0)
    inputs = (0.1 * torch.randn(1, 2, length), torch.randn(1, 4, 2048, -(-length // 1024)))

    with torch.no_grad():
        # Before the export, after which the model gives other results.
        expected = [output.clone() for output in network(*inputs)]
        torch.onnx.export(
            network,
            inputs,
            options.output,
            input_names=["mix", "spectrum"],
            output_names=["waves", "spectra"],
            opset_version=17,
            dynamo=False,
        )

    onnx.checker.check_model(options.output)
    session = onnxruntime.InferenceSession(options.output, providers=["CPUExecutionProvider"])
    actual = session.run(None, {"mix": inputs[0].numpy(), "spectrum": inputs[1].numpy()})
    worst = max(float(numpy.abs(a - e.numpy()).max() / numpy.abs(e.numpy()).max()) for a, e in zip(actual, expected))
    if worst > 1e-3:
        raise SystemExit(f"The converted model differs from the original by {worst:.2e}")

    with open(options.output, "rb") as file:
        print(options.output, hashlib.sha256(file.read()).hexdigest(), f"largest difference {worst:.1e}")


if __name__ == "__main__":
    main()
