"""Create a source ZIP without local development documents or build products."""

from pathlib import Path, PurePosixPath
import re
import subprocess
import zipfile


ROOT = Path(__file__).resolve().parents[1]
version_match = re.search(
    r"project\(stream-share VERSION ([\d.]+)",
    (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"),
)
if not version_match:
    raise ValueError("Project version not found in CMakeLists.txt")
version = version_match.group(1)
root_files = {
    ".clang-format", ".clang-tidy", ".gitignore", "CMakeLists.txt", "README.md", "README.en.md", "LICENSE"
}
source_dirs = {"cmake", "data", "src", "tests", "scripts"}
files = subprocess.check_output(
    ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], cwd=ROOT
).decode("utf-8").split("\0")
archive_dir = ROOT / "build-release-source" / "packages"
archive_dir.mkdir(parents=True, exist_ok=True)
archive_path = archive_dir / f"stream-share-{version}-source.zip"

with zipfile.ZipFile(archive_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
    for name in sorted(set(files) - {""}):
        path = PurePosixPath(name)
        if (
            name not in root_files
            and path.parts[0] not in source_dirs
            and not name.startswith(".github/workflows/")
        ):
            continue
        if any(
            part.startswith(".env") or part.endswith(".env") or ".env." in part
            for part in path.parts
        ):
            continue
        local_path = ROOT / name
        if not local_path.is_file() or local_path.is_symlink():
            raise ValueError(f"Expected a regular source file: {name}")
        archive.write(local_path, f"stream-share-{version}/{name}")

print(archive_path)
