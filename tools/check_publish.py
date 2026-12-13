"""Audit all commits reachable from HEAD before publishing the native port."""
from pathlib import PurePosixPath
import subprocess
import sys


def git(*args):
    return subprocess.check_output(["git", *args])


def allowed(name):
    path = PurePosixPath(name)
    if name in {".gitignore", "CMakeLists.txt", "ShadowNative.cmd", "ViewTextures.cmd"}:
        return True
    if len(path.parts) == 1:
        return path.suffix == ".md"
    return path.parts[0] in {"src", "tests", "tools"} and path.suffix in {
        ".h", ".hpp", ".cpp", ".py", ".md", ".glsl", ".vert", ".frag"
    }


def audit():
    seen = set()
    commits = git("rev-list", "HEAD").splitlines()
    for commit in commits:
        tree = git("ls-tree", "-rlz", commit.decode())
        for record in tree.split(b"\0"):
            if not record:
                continue
            meta, raw = record.split(b"\t", 1)
            mode, kind, oid, size = meta.split()
            name = raw.decode("utf8")
            if mode not in (b"100644", b"100755") or not allowed(name) or int(size)>524288:
                raise ValueError(f"Review excluded path or large file: {name}")
            if oid in seen:
                continue
            data = git("cat-file", "blob", oid.decode())
            if b"\0" in data:
                raise ValueError(f"Binary data: {name}")
            data.decode("utf8")
            seen.add(oid)
    print(f"Checked {len(commits)} commits, {len(seen)} unique text blobs")


if __name__ == "__main__":
    try:
        audit()
    except ValueError as error:
        sys.exit(str(error))
