"""Run a staged Mac Development app with an isolated terrain benchmark profile."""
import argparse
from pathlib import Path
import plistlib
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new output directory")
    parser.add_argument("--app", type=Path, default=HERE.parents[1] /
                        "unreal/Saved/StagedBuilds/Mac/Slonk.app")
    parser.add_argument("--land", type=Path, help="pre-generated seed 5 .land file for a return visit")
    parser.add_argument("--script", type=Path, default=HERE / "planet_descent.txt")
    parser.add_argument("--keep-llm", action="store_true",
                        help="keep Unreal memory tracking active through Mac startup (diagnostics only)")
    args = parser.parse_args()
    contents = args.app.resolve() / "Contents"
    with (contents / "Info.plist").open("rb") as stream:
        info = plistlib.load(stream)
    exe = contents / "MacOS" / info["CFBundleExecutable"]
    # A sandboxed .app cannot read a flight file in the source checkout.
    tmp = Path.home() / "Library/Containers" / info["CFBundleIdentifier"] / "Data/tmp"
    if not tmp.is_dir():
        parser.error("Launch the app once to initialize its macOS container.")
    flight = args.script.read_text(encoding="utf-8")
    if args.land and (not args.land.is_file() or args.land.suffix != ".land"):
        parser.error("--land needs an existing .land file")
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory(dir=tmp, prefix="SlonkFlight-") as directory:
        run = Path(directory)
        user = run / "user"
        land = user / "Saved/LandCache"
        land.mkdir(parents=True)
        if args.land:
            shutil.copy2(args.land, land / args.land.name)
        script = run / "route.txt"
        script.write_text(flight.replace("OUTPUT", directory), encoding="utf-8")
        cmd = [str(exe), "-windowed", "-RenderOffscreen", "-ResX=1280", "-ResY=720",
               "-ForceRes", "-nosound", "-NoMicrophone", "-nosplash", "-unattended",
               "-NoVSync", "-NoScreenMessages", "-SaveToUserDir", f"-UserDir={user}",
               f"-abslog={run / 'game.log'}", f"-SlonkScript={script}", "-csvGpuStats",
               "-stdout", "-FullStdOutLogOutput"]
        # On affected UE Mac builds the AppKit thread can pop a tag
        # while PreInit clears the tracker. Keep normal benchmarks unchanged.
        if args.keep_llm:
            cmd.append("-LLM")
        try:
            with (out / "stdout.log").open("wb") as log:
                subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=600)
        finally:
            shutil.copytree(run, out, dirs_exist_ok=True)
            for csv in out.glob("user/**/Profile*.csv"):
                shutil.copy2(csv, out / csv.name)
    if not (out / "report.json").is_file():
        raise SystemExit(f"Flight did not write report.json. Check {out / 'stdout.log'}")
    if args.land and "adopted cached land" not in (out / "stdout.log").read_text(errors="replace"):
        raise SystemExit(f"No cached land adoption recorded. Check {out / 'stdout.log'}")
    if not any(out.glob("Profile*.csv")):
        raise SystemExit(f"Missing CSV profile. Check {out / 'stdout.log'}")
    print(out / "report.json")


if __name__ == "__main__":
    main()
