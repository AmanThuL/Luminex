"""Read and write scene documents in the writer's canonical JSON form.

Numbers keep their source text, so a document that is read and written back unchanged is
byte-identical. New floats are formatted as the shortest decimal that round-trips a 32-bit float,
matching the C++ writer.
"""

from __future__ import annotations

import json
import struct


class Number(str):
    """A JSON number carried as its literal text."""


def float32(value: float) -> Number:
    single = struct.unpack("<f", struct.pack("<f", value))[0]
    if single == int(single) and abs(single) < 1e15:
        return Number(str(int(single)))
    for digits in range(1, 10):
        text = f"{single:.{digits}g}"
        if struct.unpack("<f", struct.pack("<f", float(text)))[0] == single:
            return Number(text)
    raise ValueError(f"{value} has no 9-digit float32 form")


def loads(text: str):
    return json.loads(text, parse_float=Number, parse_int=Number)


def _scalar(value) -> str:
    if isinstance(value, Number):
        return str(value)
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, int):
        return str(value)
    if isinstance(value, float):
        return str(float32(value))
    return json.dumps(value, ensure_ascii=False)


def _write(value, indent: int, out: list[str]) -> None:
    pad = "  " * indent
    if isinstance(value, dict):
        if not value:
            out.append("{}")
            return
        out.append("{\n")
        for position, (key, item) in enumerate(value.items()):
            out.append(f"{pad}  {json.dumps(key, ensure_ascii=False)}: ")
            _write(item, indent + 1, out)
            out.append(",\n" if position + 1 < len(value) else "\n")
        out.append(pad + "}")
    elif isinstance(value, list):
        if not any(isinstance(item, (dict, list)) for item in value):
            out.append("[" + ", ".join(_scalar(item) for item in value) + "]")
            return
        out.append("[\n")
        for position, item in enumerate(value):
            out.append(pad + "  ")
            _write(item, indent + 1, out)
            out.append(",\n" if position + 1 < len(value) else "\n")
        out.append(pad + "]")
    else:
        out.append(_scalar(value))


def dumps(value) -> str:
    out: list[str] = []
    _write(value, 0, out)
    return "".join(out) + "\n"
