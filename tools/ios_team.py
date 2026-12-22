"""iOS 실기기 서명에 쓸 개발 팀 고르기 (docs/APPLE_PLAN.md 결정 2: 개인 무료 계정만).

    python3 tools/ios_team.py            # Xcode에 등록된 무료 팀(Personal Team)이 하나면 그 ID를 출력
    python3 tools/ios_team.py <팀 ID>     # 그 팀이 무료 팀인지 확인하고 출력 (아니면 오류)

Xcode 설정(com.apple.dt.Xcode IDEProvisioningTeamByIdentifier)의 isFreeProvisioningTeam으로 본다.
유료(조직) 팀(isFreeProvisioningTeam = 0)은 받지 않는다: 이 이식은 개인 사용이다.
"""

from __future__ import annotations

import plistlib
import subprocess
import sys


def teams() -> list[dict]:
    raw = subprocess.run(["defaults", "export", "com.apple.dt.Xcode", "-"], capture_output=True, check=True).stdout
    by_account = plistlib.loads(raw).get("IDEProvisioningTeamByIdentifier", {})
    out: dict[str, dict] = {}
    for lst in by_account.values():
        for t in lst:
            out[t.get("teamID", "")] = t
    return [t for k, t in out.items() if k]


def main() -> int:
    all_teams = teams()
    free = [t for t in all_teams if t.get("isFreeProvisioningTeam")]
    want = sys.argv[1] if len(sys.argv) > 1 and sys.argv[1] else None
    if want:
        t = next((t for t in all_teams if t["teamID"] == want), None)
        if t is None:
            print(f"팀 {want}이(가) Xcode에 없습니다 (Xcode > Settings > Accounts)", file=sys.stderr)
            return 1
        if not t.get("isFreeProvisioningTeam"):
            print(f"팀 {want} ({t.get('teamName')}, {t.get('teamType')})은 무료 개인 팀이 아닙니다. "
                  "유료(조직) 팀으로는 서명하지 않습니다.", file=sys.stderr)
            return 1
        print(want)
        return 0
    if len(free) == 1:
        print(free[0]["teamID"])
        return 0
    if not free:
        print("Xcode에 무료 개인 팀(Personal Team)이 없습니다. Xcode > Settings > Accounts에서 개인 Apple ID를 추가하세요.",
              file=sys.stderr)
    else:
        names = ", ".join(f"{t['teamID']} ({t.get('teamName')})" for t in free)
        print(f"무료 팀이 여럿입니다: {names}. FT_IOS_TEAM=<팀 ID>로 고르세요.", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
