"""Private 16 kHz RVC subprocess. stdout is reserved for framed binary replies."""
import argparse
import json
import math
import os
from pathlib import Path
import struct
import sys

RATE = 16000
BLOCK = 1920
OVERLAP = 320
GUARD = 320
F0_WINDOW = BLOCK * 5
NONO_WINDOW = BLOCK * 17
NONO_DECODE = BLOCK * 3
HEADER = struct.Struct("<II")


def require(ok):
    if not ok:
        raise ValueError("Invalid local RVC assets or audio")


def local_file(root, relative):
    path = root / relative
    require(path.resolve(strict=True) == path and path.is_file())
    return path


def arguments():
    parser = argparse.ArgumentParser(add_help=False, allow_abbrev=False)
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--code", type=Path)
    parser.add_argument("--applio", type=Path)
    parser.add_argument("--slot", required=True, type=int)
    parser.add_argument("--pitch", required=True, type=int)
    args = parser.parse_args()
    require(args.root.is_absolute() and 0 <= args.slot < 500 and -24 <= args.pitch <= 24)
    return args


def load_voice(path, rate, synthesizer, use_f0):
    checkpoint = torch.load(path, map_location="cpu", weights_only=True)
    state = checkpoint["weight"]
    config = list(checkpoint["config"])
    require(len(config) == 18 and checkpoint.get("f0", 1) == int(use_f0))
    require(checkpoint.get("version", "v2") == "v2")
    require(state["enc_p.emb_phone.weight"].shape[1] == 768)
    if use_f0:
        require(state["enc_p.emb_pitch.weight"].shape[0] == 256)
    else:
        require("enc_p.emb_pitch.weight" not in state)
    require(config[-1] in (rate, f"{rate // 1000}k") and math.prod(config[12]) * 100 == rate)
    config[-1] = rate
    config[-3] = state["emb_g.weight"].shape[0]
    require(config[-3] > 0)
    voice = synthesizer(*config, is_half=False)
    # Training-only posterior encoder is normally omitted in exported RVC weights.
    del voice.enc_q
    inference = {k: v for k, v in state.items() if not k.startswith("enc_q.")}
    voice.load_state_dict(inference, strict=True)
    voice.dec.remove_weight_norm()
    voice.flow.remove_weight_norm()
    return voice.eval().cuda()


def load_encoder(config_path, weights_path):
    from transformers import HubertConfig, HubertModel

    config = HubertConfig.from_dict(json.loads(config_path.read_text(encoding="utf-8")))
    require(config.hidden_size == 768 and config.num_hidden_layers == 12)
    encoder = HubertModel(config)
    # PyTorch's weight_norm loader maps legacy weight_g/weight_v into parametrizations.
    state = torch.load(weights_path, map_location="cpu", weights_only=True)
    result = encoder.load_state_dict(state, strict=False)
    require(set(result.missing_keys) <= {"masked_spec_embed"})
    require(set(result.unexpected_keys) <= {"final_proj.weight", "final_proj.bias"})
    return encoder.eval().cuda()


class Stream:
    def __init__(self, encoder, predictor, voice, rate, pitch):
        self.encoder = encoder
        self.predictor = predictor
        self.voice = voice
        self.rate = rate
        self.shift = 2 ** (pitch / 12)
        # Older samples provide context immediately, with zero padding on reset.
        window = F0_WINDOW if predictor is not None else NONO_WINDOW
        self.frames = window // 160
        self.length = torch.tensor([self.frames], device="cuda")
        self.speaker = torch.tensor([0], device="cuda")
        self.history = np.zeros(window, dtype=np.float32)
        self.tail = np.zeros(OVERLAP, dtype=np.float32)
        self.fade = np.sin(np.linspace(0, math.pi / 2, OVERLAP, dtype=np.float32)) ** 2

    def reset(self):
        self.history.fill(0)
        self.tail.fill(0)

    def estimate_pitch(self, audio):
        mel = self.predictor.mel_extractor(audio, center=True)
        salience = self.predictor.mel2hidden(mel)[0].cpu().numpy()
        require(salience.shape == (self.frames + 1, 360) and np.isfinite(salience).all())
        hz = self.predictor.decode(salience[:-1], thred=0.03) * self.shift
        require(np.isfinite(hz).all() and (hz >= 0).all())
        f0 = torch.as_tensor(hz, device="cuda", dtype=torch.float32).unsqueeze(0)
        low, high = math.log1p(50 / 700), math.log1p(1100 / 700)
        indices = 1 + (torch.log1p(f0 / 700) - low) * (254 / (high - low))
        pitch = indices.clamp(1, 255).round().long()
        return pitch, f0

    def synthesize(self):
        audio = torch.from_numpy(self.history).cuda().unsqueeze(0)
        pitch, f0 = self.estimate_pitch(audio) if self.predictor is not None else (None, None)
        # HuBERT's receptive field is 80 samples wider than its 320-sample hop.
        padded = torch.nn.functional.pad(audio, (40, 40), mode="reflect")
        features = self.encoder(padded).last_hidden_state.repeat_interleave(2, dim=1)
        require(features.shape == (1, self.frames, 768))
        g = self.voice.emb_g(self.speaker).unsqueeze(-1)
        mean, logs, mask = self.voice.enc_p(features, pitch, self.length)
        latent = (mean + logs.exp() * torch.randn_like(mean) * 0.66666) * mask
        z = self.voice.flow(latent, mask, g=g, reverse=True)
        if f0 is None:
            # Keep 2.04 s for HuBERT and the flow. Decode just the last 360 ms,
            # including 200 ms of context before the overlap, block and guard.
            decoded = NONO_DECODE
            result = self.voice.dec((z * mask)[:, :, -(decoded // 160):], g=g)[0, 0]
        else:
            decoded = F0_WINDOW
            result = self.voice.dec(z * mask, f0, g=g)[0, 0]
        require(result.is_cuda and result.numel() == decoded * self.rate // RATE)
        waveform = result.float().cpu().numpy()
        require(np.isfinite(waveform).all())
        converted = resample_poly(waveform, RATE, self.rate)
        require(converted.shape == (decoded,) and np.isfinite(converted).all())
        return converted

    def convert(self, raw):
        require(len(raw) == 2 * BLOCK)
        self.history[:-BLOCK] = self.history[BLOCK:]
        self.history[-BLOCK:] = np.frombuffer(raw, dtype="<i2") / 32768.0
        # Hold back 20 ms of future context and 20 ms of converted overlap.
        start = -(BLOCK + OVERLAP + GUARD)
        if not self.history[start:].any():
            self.tail.fill(0)
            return bytes(BLOCK * 2)
        converted = self.synthesize()
        current = converted[start:-GUARD]
        source = self.history[start:start + BLOCK]
        if source.any():
            require(not np.allclose(current[:BLOCK], source, rtol=0, atol=1 / 32768))
        current[:OVERLAP] = self.fade * current[:OVERLAP] + (1 - self.fade) * self.tail
        self.tail[:] = current[BLOCK:]
        pcm = np.rint(current[:BLOCK] * 32768).clip(-32768, 32767).astype("<i2").tobytes()
        require(len(pcm) == BLOCK * 2 and (pcm != raw or not any(raw)))
        return pcm


def serve(stream, output):
    generation = None
    while True:
        packet = sys.stdin.buffer.read(HEADER.size + BLOCK * 2)
        if not packet:
            return
        require(len(packet) == HEADER.size + BLOCK * 2)
        new_generation, sequence = HEADER.unpack_from(packet)
        if generation != new_generation:
            stream.reset()
            generation = new_generation
        converted = stream.convert(packet[HEADER.size:])
        output.write(HEADER.pack(generation, sequence) + converted)
        output.flush()


def main(output):
    global torch, np, resample_poly
    error = b"ARGS"
    try:
        args = arguments()
        error = b"FILE"
        root = args.root.resolve(strict=True)
        code = (args.code or root).resolve(strict=True)
        applio = args.applio or Path(os.environ.get("EM_APPLIO_ROOT") or Path.home() / "Applio")
        require(applio.is_absolute())
        applio = applio.resolve(strict=True)
        slot = Path("model_dir") / str(args.slot)
        metadata = local_file(root, slot / "params.json")
        pack = Path("voice_changer/RVC/inferencer/rvc_models/infer_pack")
        for module in ("models", "commons", "modules", "attentions", "transforms"):
            local_file(code, pack / (module + ".py"))
        predictor_module = local_file(applio, "rvc/lib/predictors/RMVPE.py")
        predictor_weights = local_file(applio, "rvc/models/predictors/rmvpe.pt")
        content = Path("rvc/models/embedders/contentvec")
        config = local_file(applio, content / "config.json")
        encoder_weights = local_file(applio, content / "pytorch_model.bin")
        error = b"SLOT"
        info = json.loads(metadata.read_text(encoding="utf-8"))
        # W-Okada's generated slots can defer assigning an index until discovery.
        require(info["slotIndex"] in (-1, args.slot) and info["voiceChangerType"] == "RVC")
        use_f0 = info["f0"]
        require(isinstance(use_f0, bool) and info["isONNX"] is False)
        require(info["modelType"] == ("pyTorchRVCv2" if use_f0 else "pyTorchRVCv2Nono"))
        name = info["modelFile"]
        require(Path(name).suffix.lower() == ".pth" and not any(c in name for c in "/\\:"))
        rate = info["samplingRate"]
        require(rate in (32000, 40000, 48000))
        error = b"FILE"
        weights = local_file(root, slot / name)
        error = b"DEPS"
        import torch
        import numpy as np
        from scipy.signal import resample_poly

        error = b"CUDA"
        require(torch.cuda.is_available())
        torch.cuda.set_device(0)
        # Leave space for the game. This estimate is only an early warning,
        # since actual CUDA allocations also depend on decoder and drivers.
        free, _ = torch.cuda.mem_get_info()
        required = weights.stat().st_size + encoder_weights.stat().st_size
        if use_f0:
            required += predictor_weights.stat().st_size
        error = b"VRAM"
        require(free > required + 512 * 1024**2)
        torch.set_num_threads(1)
        torch.set_float32_matmul_precision("high")
        error = b"DEPS"
        sys.path.append(str(code / pack.parent))
        if use_f0:
            sys.path.append(str(predictor_module.parent))
            from infer_pack.models import SynthesizerTrnMs768NSFsid as Synthesizer
            from RMVPE import RMVPE0Predictor
        else:
            from infer_pack.models import SynthesizerTrnMs768NSFsid_nono as Synthesizer

        error = b"LOAD"
        voice = load_voice(weights, rate, Synthesizer, use_f0)
        encoder = load_encoder(config, encoder_weights)
        predictor = RMVPE0Predictor(str(predictor_weights), device="cuda") if use_f0 else None
        stream = Stream(encoder, predictor, voice, rate, args.pitch)
        error = b"WARM"
        with torch.inference_mode():
            tone = np.sin(np.arange(BLOCK) * (2 * math.pi * 200 / RATE))
            probe = (tone * 6000).astype("<i2").tobytes()
            stream.history[:] = np.tile(tone, stream.history.size // BLOCK) * (6000 / 32768)
            require(any(stream.convert(probe)))
            stream.reset()
            torch.cuda.synchronize()
            error = None
            output.write(b"RVC1")
            output.flush()
            serve(stream, output)
        return 0
    except BaseException:
        if error is not None:
            if "torch" in globals() and isinstance(sys.exception(), torch.cuda.OutOfMemoryError):
                error = b"VRAM"
            output.write(b"ERR!" + error)
            output.flush()
        return 1


if __name__ == "__main__":
    sys.dont_write_bytecode = True
    os.environ.update(HF_HUB_OFFLINE="1", TRANSFORMERS_OFFLINE="1",
                      HF_HUB_DISABLE_TELEMETRY="1", TORCH_FORCE_WEIGHTS_ONLY_LOAD="1")
    if os.name == "nt":
        import msvcrt
        msvcrt.setmode(0, os.O_BINARY)
        msvcrt.setmode(1, os.O_BINARY)
    # Keep even native libraries' diagnostics off the protocol descriptor.
    with os.fdopen(os.dup(1), "wb") as channel, open(os.devnull, "wb") as sink:
        os.dup2(sink.fileno(), 1)
        os.dup2(sink.fileno(), 2)
        sys.exit(main(channel))
