"""Builds the game folder from the installed Black & White (Italian, patched to 1.42), without an installer.

Usage: python tools/build.py [--src black-and-white.zip | --src installed\\folder] [--out game]

The source is a ZIP of an installed copy (folder Black-and-White inside, runblack.exe 1.3 with the unofficial 1.42
patch, PE time stamp 0x3d0ecf82) or that folder itself. Left out: the copy protection's driver and helper
(secdrv.sys, drvmgt.dll, no longer used by the patched exe), the d3dim wrappers of the 1.42 patch (the port draws
with its own renderer), the registry tool of the patch (Setup.exe), EA's registration and uninstall files, the
previous owner's profiles and the patch backups, shortcuts and logs.
Two changes. The 12 texts an official patch added (Scripts/InfoScriptPatch2.txt), English in the Italian edition,
are translated. LHLogR.dll (the Lionhead DLLs' registry code) imports its registry functions from ddraw.dll instead
of ADVAPI32.dll. Windows then starts the port's ddraw.dll before the Lionhead DLLs, which write to the registry while
they start, so every key goes to registry.ini and nothing to the Windows registry.
The port's own files (ddraw.dll, BlackAndWhiteRevived.ini) are copied by build.bat / tools/make_dist.ps1.
Usage for an existing game folder: python tools/build.py --patch-only [--out game]
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXE = 'runblack.exe'
EXE_MD5 = '44dcf02750625f0775126dca687c4a1d'   # 1.3 + unofficial patch 1.42, PE time stamp 0x3d0ecf82
ZIP = 'black-and-white.zip'
SEVEN_ZIP = Path(os.environ.get('ProgramFiles', r'C:\Program Files')) / '7-Zip' / '7z.exe'

# paths relative to the game folder, lower case; a folder leaves out everything in it
LEFT_OUT = {
    'secdrv.sys', 'drvmgt.dll', 'e.dll', 'd3dim.dll', 'd3dim700.dll', 'setup.exe', 'msvcrt.dll', 'ereg',
    'memoryleaks.txt', 'inetlog.txt', 'unin.txt', 'autorun.txt', 'setupstrings.txt', '00000809.16', '00000809.256',
    'cover.png', 'cover.jpg', 'black & white.lnk',
}


def seven_zip(*args):
    if not SEVEN_ZIP.is_file():
        sys.exit(f'7-Zip not found: {SEVEN_ZIP}')
    subprocess.run([str(SEVEN_ZIP), *args], check=True, stdout=subprocess.DEVNULL)


LHLOG = 'LHLogR.dll'
LHLOG_MD5 = '64b65e8d1a8cd006ee054b72e56d7357'
LHLOG_MD5_PATCHED = '5f655398ce067edfa138240175d8d410'


def patch_lhlog(path):
    """LHLogR.dll: the import of ADVAPI32.dll becomes an import of ddraw.dll (same functions, the port's registry)"""
    import pefile
    data = bytearray(path.read_bytes())
    md5 = hashlib.md5(data).hexdigest()
    if md5 == LHLOG_MD5_PATCHED:
        return
    if md5 != LHLOG_MD5:
        sys.exit(f'{path}: unknown version (MD5 {md5})')
    pe = pefile.PE(data=bytes(data))
    names = [d for d in pe.DIRECTORY_ENTRY_IMPORT if d.dll.lower() == b'advapi32.dll']
    if len(names) != 1:
        sys.exit(f'{path}: ADVAPI32.dll import not found')
    off = pe.get_offset_from_rva(names[0].struct.Name)
    old, new = b'ADVAPI32.dll\0', b'ddraw.dll\0\0\0\0'
    assert data[off:off + len(old)] == old and len(new) == len(old)
    data[off:off + len(new)] = new
    path.write_bytes(data)


# Scripts/InfoScriptPatch2.txt: the 12 texts an official patch added, left in English in the Italian edition
PATCH_TEXT = 'Scripts/InfoScriptPatch2.txt'
PATCH_TEXT_MD5 = '5b665ef476abf2cb6d2d036e08e03af5'
PATCH_TEXT_IT = {
    'Invalid Patch text string': 'Testo della patch non valido',
    'Locked': 'Bloccato',
    'Lock Channel': 'Blocca canale',
    'Maximum Users': 'Numero massimo di utenti',
    'Please choose from one of the following options:': 'Scegli una delle seguenti opzioni:',
    'Start the game normally': 'Inizia la partita normalmente',
    'Skip straight to the Creature select': 'Passa subito alla scelta della Creatura',
    'Skip all of the Creature tutorial': 'Salta tutto il tutorial della Creatura',
    'Keep your old Creature': 'Tieni la tua vecchia Creatura',
    'Refresh List': 'Aggiorna elenco',
    'Game Name Filter:': 'Filtro nome partita:',
    'Use Apprentice': 'Usa apprendista',
}


def translate_patch_text(path):
    """the patch's texts in Italian, in the file's own encoding (UTF-16 LE with BOM, CRLF)"""
    data = path.read_bytes()
    text = data.decode('utf-16')
    if all(f'"{it}")' in text for it in PATCH_TEXT_IT.values()):
        return
    if hashlib.md5(data).hexdigest() != PATCH_TEXT_MD5:
        sys.exit(f'{path}: unknown version')
    for en, it in PATCH_TEXT_IT.items():
        assert text.count(f'"{en}")') == 1, en
        text = text.replace(f'"{en}")', f'"{it}")')
    path.write_bytes(text.encode('utf-16'))   # BOM + little endian, as the original


def apply_changes(game):
    patch_lhlog(game / LHLOG)
    translate_patch_text(game / PATCH_TEXT)


def find_game(folder):
    """the folder holding runblack.exe"""
    for exe in folder.rglob(EXE):
        return exe.parent
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--src', type=Path, default=ROOT / ZIP, help=f'{ZIP} or an installed game folder')
    ap.add_argument('--out', type=Path, default=ROOT / 'game', help='the game folder to write')
    ap.add_argument('--patch-only', action='store_true', help='only apply the two changes to the --out folder')
    args = ap.parse_args()

    if args.patch_only:
        apply_changes(args.out)
        print(f'{args.out}: patched')
        return

    if not args.src.exists():
        sys.exit(f'{args.src} not found: give the game with --src')
    if args.out.exists():
        sys.exit(f'{args.out} exists: remove it first')

    (ROOT / 'scratch').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / 'scratch') as t:
        if args.src.is_dir():
            files = find_game(args.src)
        else:
            seven_zip('x', '-y', f'-o{t}', str(args.src))
            files = find_game(Path(t))
        if not files:
            sys.exit(f'{args.src}: {EXE} not found')
        md5 = hashlib.md5((files / EXE).read_bytes()).hexdigest()
        if md5 != EXE_MD5:
            sys.exit(f'{files / EXE}: not the patched 1.42 build (MD5 {md5})')

        def ignore(folder, names):
            rel = Path(folder).relative_to(files)
            out = [n for n in names if str(rel / n).lower().replace('\\', '/').removeprefix('./') in LEFT_OUT]
            if rel == Path('Profiles'):
                out += names            # the previous owner's profiles and the patch backups
            return out

        shutil.copytree(files, args.out, ignore=ignore)
        apply_changes(args.out)

    count = sum(1 for p in args.out.rglob('*') if p.is_file())
    print(f'{args.out}: {count} files. Now run build.bat for the port\'s ddraw.dll.')


if __name__ == '__main__':
    main()
