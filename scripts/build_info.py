Import("env")
import subprocess
import json
from pathlib import Path
from datetime import datetime

root = Path(env.subst("$PROJECT_DIR"))
def git(*args):
    try:
        return subprocess.check_output(["git", *args], cwd=str(root), stderr=subprocess.DEVNULL, encoding="utf-8").strip()
    except (OSError, subprocess.SubprocessError):
        return None

commit = git("rev-parse", "--short=12", "HEAD") or "unknown"
branch = git("rev-parse", "--abbrev-ref", "HEAD") or "unknown"
status = git("status", "--porcelain")
dirty = "unknown" if status is None else ("dirty" if status else "clean")
now = datetime.now().astimezone()
out = Path(env.subst("$BUILD_DIR")) / "generated"
out.mkdir(parents=True, exist_ok=True)
values = {"FW_GIT_COMMIT": commit, "FW_GIT_BRANCH": branch, "FW_GIT_STATE": dirty,
          "FW_BUILD_DATE": now.strftime("%Y-%m-%d"), "FW_BUILD_TIME": now.strftime("%H:%M:%S %z")}
(out / "build_info_generated.h").write_text("#pragma once\n" + "".join("#define " + k + " " + json.dumps(v, ensure_ascii=True) + "\n" for k,v in values.items()), encoding="utf-8")
env.Append(CPPPATH=[str(out)])
