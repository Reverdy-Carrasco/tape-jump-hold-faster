#!/usr/bin/env python3
"""Build tape-jump-hold with an open-field checkout's tools and headers.

    python3 build.py test --open-field <checkout>    run the host tests
    python3 build.py      --open-field <checkout>    build tape-jump-hold.pack and check it

The checkout needs open-xy and its toolchain inside it (its docs/build.md). It is copied into a temporary folder and
never written to. Last built against open-field commit afed89716566089e00dffc61f24755373676d364.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
NAME = "tape-jump-hold"


def run(command, cwd):
    subprocess.run(command, cwd=cwd, check=True)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("what", nargs="?", default="pack", choices=["pack", "test"])
    p.add_argument("--open-field", default=os.environ.get("OPEN_FIELD"), help="the checkout (or the variable OPEN_FIELD)")
    a = p.parse_args()
    if not a.open_field:
        p.error("name the open-field checkout with --open-field")
    field = os.path.abspath(a.open_field)
    with tempfile.TemporaryDirectory() as tmp:
        if a.what == "test":
            exe = os.path.join(tmp, "test")
            run(["c++", "-std=gnu++11", "-Wall", "-Wno-misleading-indentation", "-fsanitize=undefined", "-DOP1F_HOST",
                 "-I", os.path.join(field, "module"), os.path.join(HERE, "tests", "test.cpp"), "-o", exe], HERE)
            run([exe], HERE)
            return
        for part in ("tools", "linker", "module", "profiles"):
            shutil.copytree(os.path.join(field, part), os.path.join(tmp, part))
        os.symlink(os.path.join(field, "open-xy"), os.path.join(tmp, "open-xy"))
        shutil.copytree(os.path.join(HERE, "src"), os.path.join(tmp, NAME, "src"))
        shutil.copy(os.path.join(HERE, "recipe.json"), os.path.join(tmp, NAME))
        tool = [sys.executable, "-I", "tools/pack_build.py"]
        card = NAME + "/src/tape_jump_hold_card.s"
        if os.path.exists(os.path.join(tmp, card)):
            os.remove(os.path.join(tmp, card))
        recipe = NAME + "/recipe.json"
        run(tool + ["card", "--recipe", recipe, "--out", card], tmp)
        run(tool + ["build3", "--recipe", recipe, "--profile", "profiles/op1f-1.7.3.json", "--out", "out.pack"], tmp)
        run(tool + ["check", "--pack", "out.pack"], tmp)
        shutil.copy(os.path.join(tmp, card), os.path.join(HERE, "src"))
        shutil.copy(os.path.join(tmp, "out.pack"), os.path.join(HERE, NAME + ".pack"))
        print("built " + os.path.join(HERE, NAME + ".pack"))


if __name__ == "__main__":
    main()
