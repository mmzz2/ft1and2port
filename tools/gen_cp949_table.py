"""UTF-16 → CP949 변환표(engine/core/cp949_table.inc)를 Python 코덱으로 만든다.

    python tools/gen_cp949_table.py

표준 문자 집합 표다 (게임 데이터와 상관없음). exe 리소스(대화상자·메뉴, UTF-16)의 글을 엔진 글꼴(CP949)로 바꿀 때 쓴다.
"""
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "engine" / "core" / "cp949_table.inc"


def main():
    pairs = {}
    for lead in range(0x81, 0xFF):
        for trail in range(0x41, 0xFF):
            try:
                ch = bytes([lead, trail]).decode("cp949")
            except UnicodeDecodeError:
                continue
            if len(ch) == 1 and ord(ch) < 0x10000 and ord(ch) not in pairs:
                pairs[ord(ch)] = (lead << 8) | trail
    items = sorted(pairs.items())
    lines = ["// 자동 생성: tools/gen_cp949_table.py (Python cp949 코덱). 손으로 고치지 않는다.",
             f"// {len(items)}개: UTF-16 코드 단위 오름차순 → CP949 2바이트 (앞 바이트 << 8 | 뒤 바이트)",
             "static const uint16_t kCp949Uni[] = {"]
    for i in range(0, len(items), 16):
        lines.append("    " + ",".join(f"0x{u:04X}" for u, _ in items[i:i + 16]) + ",")
    lines.append("};")
    lines.append("static const uint16_t kCp949Code[] = {")
    for i in range(0, len(items), 16):
        lines.append("    " + ",".join(f"0x{c:04X}" for _, c in items[i:i + 16]) + ",")
    lines.append("};")
    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(len(items), "개")


if __name__ == "__main__":
    main()
