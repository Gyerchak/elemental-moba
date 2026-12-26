#!/usr/bin/env python3
"""Request an evidence-linked review from an installed, local Ollama model. Never run model output."""
import argparse
import base64
import http.client
import json
from pathlib import Path
import sys

sys.dont_write_bytecode = True
from case import SYSTEM, arguments, build


def api(endpoint, payload=None):
    # Fixed loopback endpoint. No proxy lookup, redirects, model downloads or remote fallback.
    client = http.client.HTTPConnection("127.0.0.1", 11434, timeout=180)
    try:
        client.request("GET" if payload is None else "POST", "/api/" + endpoint,
                       body=None if payload is None else json.dumps(payload, allow_nan=False).encode(),
                       headers={"Content-Type": "application/json"})
        response = client.getresponse()
        if response.status != 200:
            raise ValueError(f"Ollama {endpoint} returned HTTP {response.status}")
        body = response.read(2_000_001)
        if len(body) > 2_000_000:
            raise ValueError("Ollama response too large")
        result = json.loads(body)
        if not isinstance(result, dict):
            raise ValueError("invalid Ollama response")
        return result
    finally:
        client.close()


def local_model(name, with_image):
    installed = api("tags").get("models", [])
    entry = next((row for row in installed if row.get("name") == name), None)
    if not entry or "cloud" in name.lower() or entry.get("remote_host") or entry.get("remote_model"):
        raise ValueError("choose the exact name and tag of a local model from ollama list")
    meta = api("show", {"model": name})
    if meta.get("remote_host") or meta.get("remote_model") or not meta.get("model_info"):
        raise ValueError("cannot confirm a local model")
    if with_image and "vision" not in meta.get("capabilities", []):
        raise ValueError("--image requires an installed model with vision support")
    return meta.get("capabilities", [])


def load_image(path):
    with path.open("rb") as stream:
        image = stream.read(8 * 1024 * 1024 + 1)
    if len(image) > 8 * 1024 * 1024 or not image.startswith((b"\x89PNG\r\n\x1a\n", b"\xff\xd8\xff")):
        raise ValueError("use a PNG or JPEG up to 8 MiB")
    return base64.b64encode(image).decode("ascii")


def review(packet, model, image=None, cpu=False):
    capabilities = local_model(model, bool(image))
    ids = [row["id"] for row in packet["evidence"]]
    fields = {key: {"type": "string", "minLength": 1, "maxLength": 480}
              for key in ("observation", "hypothesis", "falsifier")}
    tests = packet["available_tests"]
    fields["next_check"] = {"type": "string", "enum": list(tests)}
    fields["evidence"] = {"type": "array", "minItems": 1, "maxItems": len(ids), "items": {"type": "string", "enum": ids}}
    schema = {"type": "object", "properties": fields, "required": list(fields), "additionalProperties": False}
    payload = dict(model=model, system=SYSTEM, stream=False, format=schema, keep_alive=0,
                   options=dict(temperature=0, num_predict=640, num_ctx=4096),
                   prompt="Review this case using only the listed evidence. If it is clean, say so.\n" + json.dumps(packet))
    if cpu:
        payload["options"]["num_gpu"] = 0
    if "thinking" in capabilities:
        payload["think"] = False
    if image:
        payload["images"] = [load_image(image)]
    answer = api("generate", payload)
    if not answer.get("done") or answer.get("done_reason") == "length":
        raise ValueError("incomplete model response")
    data = json.loads(answer["response"])
    if not isinstance(data, dict) or data.keys() != fields.keys():
        raise ValueError("model did not return the required fields")
    refs = data["evidence"]
    if not isinstance(refs, list) or not 1 <= len(refs) <= len(ids) or any(r not in ids for r in refs):
        raise ValueError("model cited unknown evidence")
    for key in fields.keys() - {"evidence"}:
        value = data[key]
        if not isinstance(value, str) or not value.strip() or len(value) > 480:
            raise ValueError("invalid model response field")
    if data["next_check"] not in tests:
        raise ValueError("model chose an unknown test")
    return {"model": model, "verified": False, "test": tests[data["next_check"]], "review": data, "case": packet}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    arguments(parser)
    parser.add_argument("--model", required=True, help="exact local tag reported by ollama list")
    parser.add_argument("--cpu", action="store_true", help="request CPU inference")
    parser.add_argument("--image", type=Path, help="explicitly include this PNG or JPEG with a vision model")
    parser.add_argument("--out", type=Path, help="new local JSON file, default stdout")
    args = parser.parse_args()
    try:
        result = review(build(args), args.model, args.image, args.cpu)
        encoded = json.dumps(result, indent=2, allow_nan=False)
        if args.out:
            with args.out.open("x", encoding="utf-8") as handle:
                handle.write(encoded + "\n")
            print(args.out)
        else:
            print(encoded)
    except (OSError, ValueError, KeyError, TypeError, http.client.HTTPException) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
