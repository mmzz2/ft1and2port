"""가져오기 판본 표(engine/core/import_table.inc)를 이미지 묶음에서 만든다.

    python tools/gen_import_table.py <묶음 폴더> [<묶음 폴더> ...]

표에는 원본 내용이 들어가지 않는다: 묶음 이름, exe의 크기·CRC32, 꺼낼 파일의 경로·크기, CD 이미지 크기·음악 트랙 수뿐.
꺼낼 파일 = 게임 폴더 안 하위 폴더의 파일 (Save 제외) + 원본판 exe(FTO_O.EXE → Ft.exe).
"""
import os
import re
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fat16 import Fat  # noqa: E402

GAMES = {'FT': 2, 'FTACTICS': 1}  # 게임 폴더 이름(대문자) → 게임 번호
EXE = 'FTO_O.EXE'
SKIP_DIRS = {'SAVE'}
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'engine', 'core', 'import_table.inc')


def scan(bundle):
    img = os.path.join(bundle, 'image.img')
    cue = os.path.join(bundle, 'DosBox', 'CD', 'Audio.cue')
    fat = Fat(img)
    roots = [(n, GAMES[n.upper()]) for n, attr, _, _ in fat.listdir('') if attr & 0x10 and n.upper() in GAMES]
    if len(roots) != 1:
        raise SystemExit(f'{img}: 게임 폴더를 찾지 못함')
    root, game = roots[0]
    files = []
    exe = None
    for p, info in fat.walk(root):
        if info is None:
            continue
        rel = p[len(root) + 1:]
        parts = rel.split('/')
        if len(parts) == 1:
            if rel.upper() == EXE:
                data = fat.read_file(info)
                exe = (info[1], zlib.crc32(data) & 0xFFFFFFFF)
            continue
        if parts[0].upper() in SKIP_DIRS:
            continue
        files.append((rel, info[1]))
    if exe is None:
        raise SystemExit(f'{img}: {EXE} 없음')
    text = open(cue, encoding='ascii').read()
    tracks = len(re.findall(r'TRACK\s+\d+\s+AUDIO', text))
    bin_size = os.path.getsize(os.path.join(os.path.dirname(cue), 'Audio.bin'))
    files.sort(key=lambda f: f[0].upper())
    return dict(name=os.path.basename(os.path.normpath(bundle)), game=game, root=root, exe=exe, files=files,
                tracks=tracks, bin_size=bin_size)


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    vs = [scan(b) for b in sys.argv[1:]]
    out = ['// 자동 생성: tools/gen_import_table.py. 손으로 고치지 않는다.',
           '// 가져오기 판본 표: 원본 내용 없이 이름·크기·CRC32만.', '']
    for i, v in enumerate(vs):
        out.append(f'static const ImportFile kFiles{i}[] = {{')
        for rel, size in v['files']:
            out.append(f'    {{"{rel}", {size}u}},')
        out.append('};')
    out.append('')
    out.append('static const ImportVersion kVersions[] = {')
    for i, v in enumerate(vs):
        size, crc = v['exe']
        out.append(f'    {{"{v["name"]}", {v["game"]}, "{v["root"]}", "{EXE}", {size}u, 0x{crc:08X}u, kFiles{i}, '
                   f'sizeof kFiles{i} / sizeof kFiles{i}[0], {v["tracks"]}, {v["bin_size"]}ull}},')
    out.append('};')
    with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out) + '\n')
    for v in vs:
        print(f'{v["name"]}: FT{v["game"]} {v["root"]} 파일 {len(v["files"])} 트랙 {v["tracks"]}')


if __name__ == '__main__':
    main()
