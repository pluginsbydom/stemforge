from __future__ import annotations

import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import stem_worker


class WorkerTests(unittest.TestCase):
    def make_request(self, root: Path) -> dict:
        source = root / "Tést song.wav"
        source.write_bytes(b"not real audio, sufficient for protocol tests")
        return {
            "jobId": "job-123",
            "inputPath": str(source),
            "outputDir": str(root / "cache"),
            "model": stem_worker.MODEL_NAME,
            "device": "auto",
        }

    def test_validate_request_accepts_unicode_and_resolves_paths(self):
        with tempfile.TemporaryDirectory() as temporary:
            request = stem_worker.validate_request(self.make_request(Path(temporary)))
            self.assertTrue(request["inputPath"].is_absolute())
            self.assertTrue(request["outputDir"].is_dir())

    def test_json_protocol_decodes_utf8_paths_independent_of_windows_locale(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            request = self.make_request(root)
            # An unsupported model stops immediately after JSON/path validation,
            # keeping this a fast protocol test without importing Demucs.
            request["model"] = "unicode-protocol-check"
            environment = os.environ.copy()
            environment["PYTHONIOENCODING"] = "cp1250"
            result = subprocess.run(
                [sys.executable, str(Path(stem_worker.__file__))],
                input=(json.dumps(request, ensure_ascii=False) + "\n").encode("utf-8"),
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                env=environment,
                check=False,
            )
            events = [json.loads(line) for line in result.stdout.decode("utf-8").splitlines()]
            self.assertEqual(events[-1]["code"], "RequestError")
            self.assertIn("Unsupported model", events[-1]["message"])

    def test_validate_request_rejects_unsupported_model_and_extension(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            request = self.make_request(root)
            request["model"] = "unknown"
            with self.assertRaises(stem_worker.RequestError):
                stem_worker.validate_request(request)

            request = self.make_request(root)
            other = root / "song.txt"
            other.write_text("x")
            request["inputPath"] = str(other)
            with self.assertRaises(stem_worker.RequestError):
                stem_worker.validate_request(request)

    def test_fingerprint_changes_with_content_and_settings(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "song.wav"
            source.write_bytes(b"one")
            first = stem_worker.source_fingerprint(source)
            source.write_bytes(b"two")
            second = stem_worker.source_fingerprint(source)
            self.assertNotEqual(first, second)
            self.assertEqual(len(first), 64)

    def test_safe_names_and_stem_names_are_deterministic(self):
        root = Path("C:/cache")
        source = Path('bad<>:"name?.wav')
        paths = stem_worker.stem_paths(root, source)
        self.assertEqual(tuple(paths), stem_worker.STEM_NAMES)
        self.assertTrue(all(path.suffix == ".wav" for path in paths.values()))
        self.assertTrue(all("?" not in path.name and '"' not in path.name for path in paths.values()))

    def test_manifest_requires_all_existing_stems(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            fingerprint = "a" * 64
            files = stem_worker.stem_paths(directory, Path("song.wav"))
            for path in files.values():
                path.write_bytes(b"stem")
            manifest = {
                "fingerprint": fingerprint,
                "settingsVersion": stem_worker.SETTINGS_VERSION,
                "stems": [{"name": name, "path": str(path)} for name, path in files.items()],
            }
            (directory / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
            self.assertIsNotNone(stem_worker.load_valid_manifest(directory, fingerprint))
            files["piano"].unlink()
            self.assertIsNone(stem_worker.load_valid_manifest(directory, fingerprint))


if __name__ == "__main__":
    unittest.main()
