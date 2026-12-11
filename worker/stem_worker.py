"""StemForge local Demucs worker.

Reads one JSON object from stdin and writes newline-delimited JSON events to
stdout. All human-readable diagnostics are written to stderr.
"""

from __future__ import annotations

import hashlib
import json
import os
import re
import shutil
import sys
import time
import traceback
from pathlib import Path
from typing import Any, Callable

MODEL_NAME = "htdemucs_6s"
SETTINGS_VERSION = "stemforge-htdemucs6-v1"
STEM_NAMES = ("vocals", "drums", "bass", "guitar", "piano", "other")
SUPPORTED_EXTENSIONS = {".wav", ".flac", ".mp3"}


class RequestError(ValueError):
    """The caller sent an invalid or unsafe request."""


def configure_utf8_stdio() -> None:
    """Make the JSON pipe encoding independent of the Windows locale."""
    for stream in (sys.stdin, sys.stdout, sys.stderr):
        reconfigure = getattr(stream, "reconfigure", None)
        if reconfigure is not None:
            reconfigure(encoding="utf-8", errors="strict")


def emit(event_type: str, **payload: Any) -> None:
    print(json.dumps({"type": event_type, **payload}, ensure_ascii=False), flush=True)


def emit_progress(job_id: str, fraction: float, stage: str) -> None:
    emit("progress", jobId=job_id, fraction=max(0.0, min(1.0, fraction)), stage=stage)


def validate_request(raw: Any) -> dict[str, Any]:
    if not isinstance(raw, dict):
        raise RequestError("The request must be a JSON object.")

    required = ("jobId", "inputPath", "outputDir", "model", "device")
    missing = [key for key in required if not isinstance(raw.get(key), str) or not raw[key].strip()]
    if missing:
        raise RequestError("Missing or invalid fields: " + ", ".join(missing))
    if raw["model"] != MODEL_NAME:
        raise RequestError(f"Unsupported model: {raw['model']}")
    if raw["device"] not in {"auto", "cpu", "cuda"}:
        raise RequestError("device must be auto, cpu, or cuda.")

    supplied_input = Path(raw["inputPath"]).expanduser()
    if not supplied_input.is_file():
        raise RequestError(
            "The input audio file is not accessible to the worker: "
            f"{raw['inputPath']}"
        )
    input_path = supplied_input.resolve()
    if input_path.suffix.lower() not in SUPPORTED_EXTENSIONS:
        raise RequestError("Only WAV, FLAC, and MP3 files are supported.")

    output_dir = Path(raw["outputDir"]).expanduser().resolve()
    output_dir.mkdir(parents=True, exist_ok=True)

    return {
        "jobId": raw["jobId"],
        "inputPath": input_path,
        "outputDir": output_dir,
        "model": raw["model"],
        "device": raw["device"],
        "force": bool(raw.get("force", False)),
    }


def safe_track_name(path: Path) -> str:
    name = re.sub(r'[<>:"/\\|?*\x00-\x1f]', "_", path.stem).rstrip(" .")
    return name[:120] or "song"


def source_fingerprint(path: Path, model: str = MODEL_NAME) -> str:
    digest = hashlib.sha256()
    digest.update(SETTINGS_VERSION.encode("utf-8"))
    digest.update(b"\0")
    digest.update(model.encode("utf-8"))
    digest.update(b"\0")
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def cache_directory(output_root: Path, fingerprint: str) -> Path:
    return output_root / f"{fingerprint[:20]}-{MODEL_NAME}-{SETTINGS_VERSION.rsplit('-', 1)[-1]}"


def stem_paths(directory: Path, source: Path) -> dict[str, Path]:
    base = safe_track_name(source)
    return {stem: directory / f"{base}-{stem}.wav" for stem in STEM_NAMES}


def load_valid_manifest(directory: Path, fingerprint: str) -> dict[str, Any] | None:
    manifest_path = directory / "manifest.json"
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, ValueError, TypeError):
        return None
    if manifest.get("fingerprint") != fingerprint or manifest.get("settingsVersion") != SETTINGS_VERSION:
        return None
    stems = manifest.get("stems")
    if not isinstance(stems, list) or {item.get("name") for item in stems if isinstance(item, dict)} != set(STEM_NAMES):
        return None
    if not all(Path(item.get("path", "")).is_file() for item in stems):
        return None
    return manifest


def complete_payload(manifest: dict[str, Any], *, cached: bool) -> dict[str, Any]:
    return {
        "jobId": manifest["jobId"],
        "manifestPath": manifest["manifestPath"],
        "cached": cached,
        "sampleRate": manifest["sampleRate"],
        "duration": manifest["duration"],
        "stems": manifest["stems"],
    }


def resolve_device(requested: str, cuda_available: bool) -> str:
    if requested == "cuda" and not cuda_available:
        raise RequestError("CUDA was requested but PyTorch cannot access a compatible NVIDIA GPU.")
    if requested == "auto":
        return "cuda" if cuda_available else "cpu"
    return requested


def ensure_disk_space(output_root: Path, input_size: int) -> None:
    required = max(input_size * 12, 512 * 1024 * 1024)
    available = shutil.disk_usage(output_root).free
    if available < required:
        raise OSError(
            f"Insufficient disk space. Approximately {required / (1024 ** 3):.1f} GB is required, "
            f"but only {available / (1024 ** 3):.1f} GB is available."
        )


def write_manifest(path: Path, manifest: dict[str, Any]) -> None:
    temporary = path.with_suffix(".json.tmp")
    temporary.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
    os.replace(temporary, path)


def run_separation(
    request: dict[str, Any],
    *,
    separator_factory: Callable[..., Any] | None = None,
) -> dict[str, Any]:
    job_id: str = request["jobId"]
    input_path: Path = request["inputPath"]
    output_root: Path = request["outputDir"]

    emit_progress(job_id, 0.03, "Fingerprinting source file…")
    fingerprint = source_fingerprint(input_path, request["model"])
    final_directory = cache_directory(output_root, fingerprint)
    existing = None if request["force"] else load_valid_manifest(final_directory, fingerprint)
    if existing is not None:
        existing["jobId"] = job_id
        emit_progress(job_id, 1.0, "Using cached stems.")
        return complete_payload(existing, cached=True)

    ensure_disk_space(output_root, input_path.stat().st_size)
    partial_directory = output_root / ".partial" / job_id
    if partial_directory.exists():
        shutil.rmtree(partial_directory)
    partial_directory.mkdir(parents=True, exist_ok=False)

    try:
        model_root = Path(
            os.environ.get("STEMFORGE_MODEL_HOME", str(output_root.parent / "models"))
        ).expanduser().resolve()
        model_root.mkdir(parents=True, exist_ok=True)
        os.environ.setdefault("HF_HOME", str(model_root / "huggingface"))
        os.environ.setdefault("TORCH_HOME", str(model_root / "torch"))

        # Demucs may start ffmpeg by name, and Windows looks in the current folder first.
        if getattr(sys, "frozen", False):
            os.chdir(Path(sys.executable).parent)

        emit_progress(job_id, 0.08, "Loading audio runtime…")
        import soundfile as sf
        import torch
        import torchaudio.functional as audio_functional
        from demucs.api import Separator

        device = resolve_device(request["device"], torch.cuda.is_available())
        try:
            source_info = sf.info(str(input_path))
            original_rate = int(source_info.samplerate)
        except Exception as exc:
            raise RequestError(f"Could not inspect the source audio: {exc}") from exc

        last_progress = {"time": 0.0, "fraction": -1.0}

        def model_progress(info: dict[str, Any]) -> None:
            audio_length = max(1, int(info.get("audio_length", 1)))
            offset = max(0, int(info.get("segment_offset", 0)))
            fraction = min(1.0, offset / audio_length)
            now = time.monotonic()
            if now - last_progress["time"] >= 0.2 or fraction >= 0.999:
                last_progress.update(time=now, fraction=fraction)
                emit_progress(job_id, 0.20 + 0.58 * fraction, f"Separating on {device.upper()}…")

        emit_progress(job_id, 0.12, f"Loading {MODEL_NAME} on {device.upper()}…")
        factory = separator_factory or Separator
        separator = factory(
            # "hf://" loads safetensors only. A bare name falls back to a pickle download, which can run code.
            model="hf://" + request["model"],
            device=device,
            shifts=1,
            overlap=0.25,
            split=True,
            progress=False,
            callback=model_progress,
        )

        emit_progress(job_id, 0.20, f"Separating on {device.upper()}…")
        _, separated = separator.separate_audio_file(input_path)
        missing = set(STEM_NAMES) - set(separated)
        if missing:
            raise RuntimeError("The model did not return: " + ", ".join(sorted(missing)))

        model_rate = int(separator.samplerate)
        first = separated[STEM_NAMES[0]]
        target_frames = round(first.shape[-1] * original_rate / model_rate)
        outputs = stem_paths(partial_directory, input_path)
        emit_progress(job_id, 0.80, "Writing synchronized float WAV files…")

        for index, stem in enumerate(STEM_NAMES):
            audio = separated[stem].detach().cpu().to(torch.float32)
            if original_rate != model_rate:
                audio = audio_functional.resample(audio, model_rate, original_rate)
            if audio.shape[-1] < target_frames:
                audio = torch.nn.functional.pad(audio, (0, target_frames - audio.shape[-1]))
            else:
                audio = audio[..., :target_frames]
            sf.write(str(outputs[stem]), audio.transpose(0, 1).numpy(), original_rate, subtype="FLOAT")
            emit_progress(job_id, 0.80 + 0.15 * ((index + 1) / len(STEM_NAMES)), f"Writing {stem}…")

        if final_directory.exists():
            shutil.rmtree(final_directory)
        final_directory.parent.mkdir(parents=True, exist_ok=True)
        os.replace(partial_directory, final_directory)

        final_outputs = stem_paths(final_directory, input_path)
        duration = target_frames / original_rate
        manifest_path = final_directory / "manifest.json"
        manifest = {
            "schemaVersion": 1,
            "settingsVersion": SETTINGS_VERSION,
            "jobId": job_id,
            "fingerprint": fingerprint,
            "model": request["model"],
            "device": device,
            "inputPath": str(input_path),
            "manifestPath": str(manifest_path),
            "sampleRate": original_rate,
            "duration": duration,
            "channels": 2,
            "format": "WAV/32-bit float",
            "stems": [{"name": stem, "path": str(final_outputs[stem])} for stem in STEM_NAMES],
        }
        write_manifest(manifest_path, manifest)
        emit_progress(job_id, 1.0, "Separation complete.")
        return complete_payload(manifest, cached=False)
    except Exception:
        if partial_directory.exists():
            shutil.rmtree(partial_directory, ignore_errors=True)
        raise


def main() -> int:
    configure_utf8_stdio()

    if "--self-test" in sys.argv:
        assert safe_track_name(Path('bad<>:"/name?.wav')) == "name_"
        assert resolve_device("auto", True) == "cuda"
        assert resolve_device("auto", False) == "cpu"
        print("StemForge worker self-test passed.")
        return 0
    if "--import-self-test" in sys.argv:
        import soundfile  # noqa: F401
        import torch
        import torchaudio.functional as audio_functional
        from demucs.api import Separator  # noqa: F401
        from demucs.hf import get_hf_model  # noqa: F401

        assert audio_functional.resample(torch.zeros(2, 44100), 44100, 48000).shape == (2, 48000)
        print("StemForge packaged worker self-test passed.")
        return 0

    job_id = "unknown"
    try:
        line = sys.stdin.readline()
        if not line:
            raise RequestError("No request was received on standard input.")
        raw = json.loads(line)
        if isinstance(raw, dict) and isinstance(raw.get("jobId"), str):
            job_id = raw["jobId"]
        request = validate_request(raw)
        job_id = request["jobId"]
        result = run_separation(request)
        emit("complete", **result)
        return 0
    except KeyboardInterrupt:
        emit("error", jobId=job_id, code="cancelled", message="Separation cancelled.")
        return 2
    except Exception as exc:
        traceback.print_exc(file=sys.stderr)
        emit("error", jobId=job_id, code=type(exc).__name__, message=str(exc) or type(exc).__name__)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
