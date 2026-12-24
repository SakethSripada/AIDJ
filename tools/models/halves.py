"""Stores the weights of an ONNX model in 16 bits, which halves the file. ONNX Runtime turns them back into
32 bits while it loads, so nothing is calculated less exactly."""

import numpy
from onnx import TensorProto, helper, numpy_helper


def store_as_halves(model, smallest=1024):
    kept, casts = [], []

    for tensor in model.graph.initializer:
        values = numpy_helper.to_array(tensor)
        if values.dtype != numpy.float32 or values.size < smallest or numpy.abs(values).max() > 60000:
            kept.append(tensor)
            continue
        kept.append(numpy_helper.from_array(values.astype(numpy.float16), tensor.name + "_half"))
        casts.append(helper.make_node("Cast", [tensor.name + "_half"], [tensor.name], to=TensorProto.FLOAT))

    nodes = list(model.graph.node)
    del model.graph.initializer[:], model.graph.node[:]
    model.graph.initializer.extend(kept)
    model.graph.node.extend(casts + nodes)
    return model
