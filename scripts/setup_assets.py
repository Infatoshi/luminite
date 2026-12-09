#!/usr/bin/env python3
"""Set up legal Terraria assets (sprites, SFX, Town.json) and pack out/sprites.atlas.

Terraria's artwork, audio, and localization files are copyrighted and never
committed to git (assets/, out/, *.atlas, *.xnb are gitignored). This script
populates a clean, human-readable asset tree from either:
  1. An already-extracted PNG/WAV asset tree (e.g. out/cs/assets or
     $LUMINITE_ROOT/out/cs/assets containing Images/ and Sounds/), OR
  2. A legal Terraria installation Content/ directory (--terraria DIR or
     /data/games/Terraria/terraria/Content), unpacked via cs/tools/XnbDump
     when dotnet is available.

Outputs:
  <assets-dir>/sprites/   readable Terraria PNG sprites
  <assets-dir>/sfx/       readable Terraria WAV sound effects
  <town-out>              en-US Town.json for hellstone builds (when found)
  <atlas-out>             packed LATL sprite atlas (via scripts/pack_sprite_atlas.py)

Example:
  python3 scripts/setup_assets.py
  python3 scripts/setup_assets.py --assets-dir /data/luminite_parity/assets \\
      --atlas-out out/sprites.atlas --mode symlink
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path


def repo_root() -> Path:
    return Path(__file__).resolve().parent.parent


def find_extracted_source(explicit: str | None, root: Path) -> Path | None:
    candidates: list[Path] = []
    if explicit:
        candidates.append(Path(explicit).expanduser())
    env_root = os.environ.get('LUMINITE_ROOT')
    if env_root:
        candidates.append(Path(env_root) / 'out' / 'cs' / 'assets')
    candidates.extend([
        root / 'out' / 'cs' / 'assets',
        Path.home() / 'dev' / 'luminite' / 'out' / 'cs' / 'assets',
    ])
    for cand in candidates:
        if (cand / 'Images').is_dir():
            return cand
    return None


def find_terraria_content(explicit: str | None) -> Path | None:
    candidates: list[Path] = []
    if explicit:
        p = Path(explicit).expanduser()
        candidates.extend([p / 'Content', p])
    candidates.extend([
        Path('/data/games/Terraria/terraria/Content'),
        Path.home() / '.local/share/Steam/steamapps/common/Terraria/Content',
        Path.home() / '.steam/steam/steamapps/common/Terraria/Content',
        Path.home() / 'Library/Application Support/Steam/steamapps/common/Terraria/Terraria.app/Contents/Resources/Content',
    ])
    for cand in candidates:
        if (cand / 'Images').is_dir() and any((cand / 'Images').glob('*.xnb')):
            return cand
    return None


def find_town_json(explicit: str | None, root: Path) -> Path | None:
    candidates: list[Path] = []
    if explicit:
        candidates.append(Path(explicit).expanduser())
    env_root = os.environ.get('LUMINITE_ROOT')
    if env_root:
        er = Path(env_root)
        candidates.extend([
            er / 'out' / 'Town.json',
            er / 'cs' / 'tModLoader' / 'src' / 'tModLoader' / 'Terraria' / 'Localization' / 'Content' / 'en-US' / 'Town.json',
        ])
    candidates.extend([
        root / 'out' / 'Town.json',
        root / 'cs' / 'tModLoader' / 'src' / 'tModLoader' / 'Terraria' / 'Localization' / 'Content' / 'en-US' / 'Town.json',
        Path.home() / 'dev' / 'luminite' / 'out' / 'Town.json',
        Path.home() / 'dev' / 'luminite' / 'cs' / 'tModLoader' / 'src' / 'tModLoader' / 'Terraria' / 'Localization' / 'Content' / 'en-US' / 'Town.json',
    ])
    for cand in candidates:
        if cand.is_file():
            return cand
    return None


def unpack_xnb_with_dotnet(content_dir: Path, out_dir: Path, root: Path) -> Path:
    xnbdump_candidates = [root / 'cs' / 'tools' / 'XnbDump']
    env_root = os.environ.get('LUMINITE_ROOT')
    if env_root:
        xnbdump_candidates.append(Path(env_root) / 'cs' / 'tools' / 'XnbDump')
    xnbdump_candidates.append(Path.home() / 'dev' / 'luminite' / 'cs' / 'tools' / 'XnbDump')
    proj = next((p for p in xnbdump_candidates if p.is_dir()), None)
    if proj is None:
        raise RuntimeError('cs/tools/XnbDump not found; pass --extracted DIR with unpacked Images/ and Sounds/')
    if shutil.which('dotnet') is None:
        raise RuntimeError('dotnet not installed; cannot run cs/tools/XnbDump on .xnb files')
    out_dir.mkdir(parents=True, exist_ok=True)
    cmd = ['dotnet', 'run', '--project', str(proj), '-c', 'Release', '--', str(content_dir), str(out_dir)]
    subprocess.run(cmd, check=True)
    return out_dir


def populate_tree(src_dir: Path, dst_dir: Path, ext: str, mode: str) -> int:
    """Populate dst_dir with files ending in ext from src_dir via symlink or copy."""
    if mode == 'symlink' and dst_dir.is_symlink():
        if dst_dir.resolve() == src_dir.resolve():
            return sum(1 for _ in src_dir.rglob(f'*{ext}'))
        dst_dir.unlink()
    if mode == 'symlink' and not dst_dir.exists():
        dst_dir.parent.mkdir(parents=True, exist_ok=True)
        dst_dir.symlink_to(src_dir.resolve())
        return sum(1 for _ in src_dir.rglob(f'*{ext}'))

    count = 0
    dst_dir.mkdir(parents=True, exist_ok=True)
    for src_file in src_dir.rglob(f'*{ext}'):
        if not src_file.is_file():
            continue
        rel = src_file.relative_to(src_dir)
        dst_file = dst_dir / rel
        dst_file.parent.mkdir(parents=True, exist_ok=True)
        if mode == 'symlink':
            if dst_file.is_symlink() and dst_file.resolve() == src_file.resolve():
                count += 1
                continue
            if dst_file.exists() or dst_file.is_symlink():
                dst_file.unlink()
            dst_file.symlink_to(src_file.resolve())
        else:
            if not dst_file.exists() or dst_file.stat().st_size != src_file.stat().st_size:
                shutil.copy2(src_file, dst_file)
        count += 1
    return count


def main() -> int:
    root = repo_root()
    ap = argparse.ArgumentParser(description='Populate legal Terraria assets/ tree and build out/sprites.atlas.')
    ap.add_argument('--terraria', default=None, help='Terraria install or Content/ directory containing .xnb files')
    ap.add_argument('--extracted', default=None, help='Already-extracted asset directory containing Images/ and Sounds/')
    ap.add_argument('--assets-dir', default=str(root / 'assets'), help='Output root for sprites/ and sfx/ (default: assets/)')
    ap.add_argument('--atlas-out', default=str(root / 'out' / 'sprites.atlas'), help='Output sprite atlas path (default: out/sprites.atlas)')
    ap.add_argument('--town-json', default=None, help='Explicit path to en-US Town.json')
    ap.add_argument('--town-out', default=str(root / 'out' / 'Town.json'), help='Destination for Town.json (default: out/Town.json)')
    ap.add_argument('--mode', choices=['symlink', 'copy'], default='symlink', help='How to populate assets/ (default: symlink)')
    ap.add_argument('--skip-atlas', action='store_true', help='Skip running scripts/pack_sprite_atlas.py')
    a = ap.parse_args()

    assets_dir = Path(a.assets_dir).expanduser()
    sprites_dir = assets_dir / 'sprites'
    sfx_dir = assets_dir / 'sfx'
    atlas_out = Path(a.atlas_out).expanduser()
    town_out = Path(a.town_out).expanduser()

    extracted = find_extracted_source(a.extracted, root)
    if extracted is None:
        content = find_terraria_content(a.terraria)
        if content is None:
            sys.stderr.write(
                'error: no extracted PNG/WAV tree or Terraria Content/ directory found.\n'
                'Pass --extracted DIR (with Images/ and Sounds/) or --terraria /path/to/Terraria/Content.\n'
            )
            return 1
        extracted = unpack_xnb_with_dotnet(content, root / 'out' / 'cs' / 'assets', root)

    images_src = extracted / 'Images'
    sounds_src = extracted / 'Sounds'
    if not images_src.is_dir():
        sys.stderr.write(f'error: missing Images/ directory under {extracted}\n')
        return 1

    n_sprites = populate_tree(images_src, sprites_dir, '.png', a.mode)
    n_sfx = populate_tree(sounds_src, sfx_dir, '.wav', a.mode) if sounds_src.is_dir() else 0

    town_src = find_town_json(a.town_json, root)
    town_status = 'missing'
    if town_src is not None:
        town_out.parent.mkdir(parents=True, exist_ok=True)
        if town_src.resolve() != town_out.resolve():
            shutil.copy2(town_src, town_out)
        town_status = str(town_out)

    atlas_bytes = 0
    if not a.skip_atlas:
        packer = root / 'scripts' / 'pack_sprite_atlas.py'
        atlas_out.parent.mkdir(parents=True, exist_ok=True)
        # Resolve sprites_dir so os.walk traverses symlinks cleanly.
        subprocess.run([sys.executable, str(packer), str(sprites_dir.resolve()), str(atlas_out)], check=True)
        atlas_bytes = atlas_out.stat().st_size

    print(
        f'setup_assets ok: source={extracted} mode={a.mode} sprites={n_sprites} '
        f'sfx={n_sfx} town_json={town_status} atlas={atlas_out} bytes={atlas_bytes}'
    )
    return 0


if __name__ == '__main__':
    sys.exit(main())
