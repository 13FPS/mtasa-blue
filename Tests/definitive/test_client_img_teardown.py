"""Run Deathmatch's IMG destructor and list cleanup with a failing stream owner."""
from pathlib import Path
import json
import subprocess
import tempfile
from uuid import uuid4

from test_lua_camera_bindings import definition, msvc_environment, sha


ROOT = Path(__file__).resolve().parents[2]
HOST = Path(__file__).with_name("ClientIMGTeardownTests.cpp")


def main():
    logic = ROOT / "Client/mods/deathmatch/logic"
    files = [logic / "CClientIMG.cpp", logic / "CClientIMGManager.cpp"]
    inputs = [*files, Path(__file__), HOST, HOST.with_name("test_lua_camera_bindings.py")]
    hashes = {str(path.relative_to(ROOT)): sha(path) for path in inputs}
    img, manager = [path.read_text(encoding="utf-8-sig") for path in files]
    # Exercise the real traversal and destructor. Only the stream callback
    # and file state are controlled by the fixture.
    methods = [definition(img, name) for name in ("CClientIMG::~CClientIMG()", "void CClientIMG::Unlink()")]
    methods.extend(definition(manager, name) for name in (
        "void CClientIMGManager::RemoveAll()", "size_t CClientIMGManager::CalculateLargestFile() const",
        "void CClientIMGManager::RemoveFromList("))
    output = ROOT / "Build/definitive-recovery" / ("img-teardown-" + uuid4().hex)
    output.mkdir(parents=True)
    scratch = ROOT / "Build/tmp/img-teardown"
    scratch.mkdir(parents=True, exist_ok=True)
    results = {}
    for arch, bits in (("x64", 64), ("x86", 32)):
        env = msvc_environment(arch)
        with tempfile.TemporaryDirectory(dir=scratch) as tmp:
            env.update(TEMP=tmp, TMP=tmp)
            work = Path(tmp)
            (work / "cleanup.inl").write_text("\n".join(methods))
            compiler = Path(env["VCTOOLSINSTALLDIR"]) / f"bin/Hostx64/{arch}/cl.exe"
            with (output / f"compile-{arch}.log").open("wb") as log:
                subprocess.run([compiler, "/std:c++20", "/EHsc", "/MT", "/nologo", "/W4", "/WX", "/I" + tmp,
                                HOST, "/Fe:cleanup.exe"], env=env, cwd=work, stdout=log, stderr=subprocess.STDOUT,
                               check=True, timeout=90)
            exe = work / "cleanup.exe"
            result = subprocess.check_output([exe], cwd=work, env=env, text=True, timeout=10).strip()
            if result != f"checks=5 bits={bits}":
                raise RuntimeError(f"Unexpected {arch} IMG teardown result: {result}")
            results[arch] = {"checks": 5, "bits": bits, "sha256": sha(exe)}
    if any(sha(ROOT / path) != digest for path, digest in hashes.items()):
        raise RuntimeError("IMG teardown inputs changed during verification")
    receipt = output / "result.json"
    receipt.write_text(json.dumps({"success": True, "sourceHashes": hashes, "results": results}, indent=2) + "\n")
    print(receipt)


if __name__ == "__main__":
    main()
