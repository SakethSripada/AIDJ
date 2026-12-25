#!/usr/bin/env python3
"""Makes the ONNX file that Spritz DJ finds keys with from MusicalKeyCNN by Alexander Sommer (MIT, code and
weights).

    git clone https://github.com/a1ex90/MusicalKeyCNN
    git -C MusicalKeyCNN checkout 61d8fc170f262410f66a12057adffc5aceea0b2c
    pip install torch onnx onnxruntime
    python key.py MusicalKeyCNN keynet.onnx

    cqt       1, 1, 105, frames     ln (1 + magnitude), as in preprocess_data.py
    logits    1, 24                 1A to 12A, then 1B to 12B
"""

import argparse
import hashlib
import os
import sys

import numpy
import onnx
import onnxruntime
import torch

WEIGHTS = "fc92072f1b9b19552ce3b74a9c8ce0cecb97633a12ae524ac0d93c05800e354e"


def main():
    arguments = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    arguments.add_argument("repository")
    arguments.add_argument("output")
    options = arguments.parse_args()

    path = os.path.join(options.repository, "checkpoints", "keynet.pt")
    with open(path, "rb") as file:
        found = hashlib.sha256(file.read()).hexdigest()
    if found != WEIGHTS:
        raise SystemExit(f"{path} is not the file this was written for: its SHA-256 is {found}")

    sys.path.insert(0, options.repository)
    from model import KeyNet

    weights = torch.load(path, map_location="cpu", weights_only=True)
    weights = weights.get("model_state_dict", weights)
    model = KeyNet(Nf=weights["conv1.conv.weight"].shape[0])
    model.load_state_dict(weights)
    model.eval()

    torch.manual_seed(0)
    sound = torch.rand(1, 1, 105, 600)
    with torch.no_grad():
        expected = model(sound).numpy()
        torch.onnx.export(
            model,
            (sound,),
            options.output,
            input_names=["cqt"],
            output_names=["logits"],
            dynamic_axes={"cqt": {3: "frames"}},
            opset_version=17,
            dynamo=False,
        )

    onnx.checker.check_model(options.output)
    session = onnxruntime.InferenceSession(options.output, providers=["CPUExecutionProvider"])
    worst = float(numpy.abs(session.run(None, {"cqt": sound.numpy()})[0] - expected).max())
    if worst > 1e-3:
        raise SystemExit(f"The converted model differs from the original by {worst:.2e}")

    with open(options.output, "rb") as file:
        print(options.output, hashlib.sha256(file.read()).hexdigest(), f"largest difference {worst:.1e}")


if __name__ == "__main__":
    main()
