# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate optional community cards from a read-only OVAStats snapshot."""
import argparse
import json
from pathlib import Path
import sqlite3
from contextlib import closing
from api import SERVER_ID, display_name, leaderboard, race_leaderboard


def report(db, server, count=25):
    if not SERVER_ID.fullmatch(server) or not 1 <= count <= 100:
        raise ValueError("Choose one server and 1 to 100 completed matches")
    cards, pools, courses = [], {}, {}
    matches = db.execute("""SELECT id,mode,map,started,profile,rule_hash FROM matches
                          WHERE server=? AND status='complete'
                          ORDER BY started DESC,id DESC LIMIT ?""", (server,count))
    for match in matches:
        participants, damage, assists, weapons = {}, {}, {}, {}
        score, swaps, timeline = [0,0], 0, []
        for e in db.execute("""SELECT kind,payload FROM events WHERE server=? AND match_id=?
                            ORDER BY sequence""", (server,match["id"])):
            kind, data = e["kind"], json.loads(e["payload"])
            player = data.get("player")
            if kind == "membership":
                participants[player] = display_name(data["name"])
            elif kind == "round_player":
                damage[player] = damage.get(player,0)+data["damage"]
                for weapon in data["weapons"]:
                    wid = weapon["weapon"]
                    weapons[wid] = weapons.get(wid,0)+weapon["damage"]
            elif kind == "score_phase":
                assists[player] = assists.get(player,0)+data["assists"]
            elif kind == "balance_swap":
                swaps += 1
                if len(timeline)<32:
                    timeline.append(data["afterRound"])
            elif kind == "race_finish" and match["mode"]=="race":
                track = (data["mapChecksum"],data["movementHash"],data["entityOverrideHash"],data["route"])
                if len(courses)<32 and track not in courses:
                    top = race_leaderboard(db,server,*track,5)
                    courses[track] = dict(map=match["map"],checksum=track[0],movement=track[1],
                                          override=track[2],route=track[3],
                                          results=[{k:v for k,v in row.items() if k in
                                                    ("name","elapsedMsec","elapsed_msec","match_id")} for row in top])
            elif kind == "match_end":
                score = [data["redScore"],data["blueScore"]]
        def award(values):
            if not values or max(values.values()) <= 0:
                return None
            best = max(values.values())
            return dict(value=best, players=[participants.get(k,"Player") for k in sorted(values) if values[k]==best])
        best = max(weapons.values(),default=0)
        cards.append(dict(match=match["id"],mode=match["mode"],map=match["map"],score=score,
                          teamSwaps=swaps,swapAfterRound=timeline,damageLeaders=award(damage),
                          supportLeaders=award(assists),
                          dominantWeapons=sorted(k for k,v in weapons.items() if v==best and best>0)))
        group = (match["mode"],match["profile"],match["rule_hash"])
        if group[0] in ("vamp","classic") and group[2] and group not in pools:
            top = leaderboard(db,server,group[1],group[2],10,group[0])
            pools[group] = dict(mode=group[0],profile=group[1],ruleHash=group[2],
                                results=[dict(name=p["name"],rating=p["rating"]) for p in top])
    return dict(schema="ova-community-v1",server=server,matches=cards,
                rankPools=list(pools.values()),raceCourses=list(courses.values()))


def export(path, server, count):
    with closing(sqlite3.connect(path.resolve(strict=True).as_uri()+"?mode=ro",uri=True)) as db:
        db.row_factory=sqlite3.Row
        db.execute("PRAGMA query_only=ON")
        db.execute("PRAGMA trusted_schema=OFF")
        db.execute("BEGIN")
        return report(db,server,count)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("database",type=Path)
    parser.add_argument("server")
    parser.add_argument("--count",type=int,default=25)
    options=parser.parse_args()
    print(json.dumps(export(options.database,options.server,options.count),ensure_ascii=True,indent=2))

