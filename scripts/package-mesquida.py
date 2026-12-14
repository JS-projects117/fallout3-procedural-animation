"""Build the FOMOD from the tested bridge and verified motion assets."""
import argparse
import hashlib
import json
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "out"
VERSION = "1.0.0-rc1"
NAME = "Fallout 3 Procedural Animation"
BANKS = ("pistol", "rifle", "revolver-speedloader", "sniper", "heavy-leftload", "energy-rifle", "heavy")
FAMILIES = "3-0 3-10 3-4 4-5 4-7 4-8 4-9 5-0 5-3 6-0 6-1 6-2 6-4 7-1 8-2 8-4 9-0 9-4".split()


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def checked_copy(source, destination, checksum):
    if digest(source) != checksum.lower():
        raise ValueError(f"Hash mismatch for {source}")
    shutil.copy2(source, destination)


def build_helpers(work, runtime, cmake):
    include = OUT / "reference-comparison/motion-matching/Motion-Matching-main"
    for name in ("hold", "hold-npc"):
        source = OUT / "distributable-trials" / name
        project = work / name
        project.mkdir()
        server = (source / "review.cpp").read_text()
        diagnostics = server.index(' if(argc>1&&strcmp(argv[1],"--features")')
        gameplay = server.index(" // Geometry reference", diagnostics)
        (project / "review.cpp").write_text(server[:diagnostics] + server[gameplay:])
        header = (source / "original-controller.hpp").read_text()
        if name == "hold":
            # Features are derived in RAM. Omit the developer's unused disk dump.
            line = 'database_save_matching_features(db,"resources/features.bin");'
            if header.count(line) != 1:
                raise ValueError("Review changed controller feature export")
            header = header.replace(line, "")
        header = "\n".join(line for line in header.splitlines() if "HOLD_QUERY_DUMP" not in line)
        (project / "original-controller.hpp").write_text(header)
        cmakelists = (source / "CMakeLists.txt").read_text().replace(
            "../../reference-comparison/motion-matching/Motion-Matching-main", f'"{include.as_posix()}"')
        (project / "CMakeLists.txt").write_text(cmakelists)
        build = project / "build"
        subprocess.run([cmake, "-S", project, "-B", build, "-G", "Visual Studio 17 2022", "-A", "x64",
                        "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded"], check=True)
        subprocess.run([cmake, "--build", build, "--config", "Release"], check=True)
        shutil.copy2(build / "Release" / f"{name}-controller.exe", runtime / name)


def package(game):
    cache = (ROOT / "build/win32/CMakeCache.txt").read_text().splitlines()
    cmake = next(line.split("=", 1)[1] for line in cache if line.startswith("CMAKE_COMMAND:INTERNAL="))
    subprocess.run([cmake, "--build", ROOT / "build/win32", "--config", "Release",
                    "--target", "fpa_mesquida_distribution"], check=True)
    installed = game / "Data/FOSE/Plugins"
    source = installed / "mesquida-runtime"
    archive = OUT / f"Fallout3-Procedural-Animation-{VERSION}.zip"
    with tempfile.TemporaryDirectory(dir=OUT) as temp:
        work = Path(temp)
        stage = work / "archive"
        plugins = stage / "Data/FOSE/Plugins"
        runtime = plugins / "mesquida-runtime"
        resources = runtime / "hold/resources"
        credits = runtime / "Credits"
        for folder in (resources, runtime / "hold-npc", credits, stage / "fomod"):
            folder.mkdir(parents=True)
        shutil.copy2(ROOT / "build/win32/Release/FalloutMesquidaDistribution.dll",
                     plugins / "FalloutMesquida.dll")
        shutil.copy2(ROOT / "config/FalloutMesquidaMotion.ini", plugins)
        validation = json.loads((source / "hold/resources/model-validation.json").read_text(encoding="utf-8-sig"))
        if not validation["passed"]:
            raise ValueError("HOLD model validation failed")
        for name in ("database.bin", "decompressor.bin", "projector.bin", "stepper.bin"):
            checked_copy(source / "hold/resources" / name, resources, validation["hashes"][name])
        build_helpers(work, runtime, cmake)
        for name in ("HOLD-LICENSE.txt", "HOLD-NOTICE.txt", "MOTION-MATCHING-LICENSE.txt", "provenance.json"):
            shutil.copy2(source / "hold" / name, credits)
        shutil.copy2(source / "MESQUIDA-LICENSE.txt", credits)
        shutil.copy2(ROOT / "licenses/LICENSE-CMU.txt", credits)
        notes = ["HOLD locomotion performance by Jonathan Foster. See HOLD-NOTICE.txt and provenance.json.",
                 "Chase run samples adapted from CMU 09_01, Bruce Hahne BVH conversion. See LICENSE-CMU.txt."]
        for bank in BANKS:
            stem = f"{bank}-motion"
            record = json.loads((OUT / f"weapon-research/{stem}-provenance.json").read_text(encoding="utf-8-sig"))
            checked_copy(source / f"{stem}.bin", runtime, record["bankSha256"])
            notes.append(f'{stem}\n{record["attribution"]}\n{record["sourceUrl"]}\n{record["licenseUrl"]}')
        (credits / "Credits.txt").write_text("\n\n".join(notes)+"\n", encoding="utf-8")
        for key in ["00004327", "0001FFEC"] + ["family-"+family for family in FAMILIES]:
            shutil.copy2(source / f"grip-{key}.txt", runtime)
        for name in ("Launch.ps1", "Play Fallout 3.cmd", "Install.txt"):
            shutil.copy2(ROOT / "release" / name, runtime)
        shutil.copy2(ROOT / "release/Install.txt", stage)
        (stage / "fomod/info.xml").write_text(
            f"<fomod><Name>{NAME}</Name><Version>{VERSION}</Version></fomod>")
        (stage / "fomod/ModuleConfig.xml").write_text(
            f'<config><moduleName>{NAME}</moduleName><requiredInstallFiles>'
            '<folder source="Data" destination="" priority="0"/>'
            '</requiredInstallFiles></config>')
        files = sorted(p for p in stage.rglob("*") if p.is_file())
        manifest = "".join(f"{digest(p)}  {p.relative_to(stage).as_posix()}\n" for p in files)
        (stage / "SHA256SUMS.txt").write_text(manifest)
        candidate = work / archive.name
        with zipfile.ZipFile(candidate, "w", zipfile.ZIP_DEFLATED, compresslevel=4) as z:
            for p in files + [stage / "SHA256SUMS.txt"]:
                z.write(p, p.relative_to(stage))
        candidate.replace(archive)
    print(archive, digest(archive))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("game", type=Path, help="tested Fallout 3 GOTY installation")
    package(cli.parse_args().game)
