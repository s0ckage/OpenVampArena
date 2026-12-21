# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with python -B test_community.py in this directory."""
import hashlib
import http.client
import json
from pathlib import Path
import secrets
import tempfile
import threading
import unittest

import api
import community


def history(mid, mode="vamp", complete=True, route=0, elapsed=3200):
    events = [("match_start", dict(matchId=mid, mode=mode, map="arena", rankProfile="standard",
                                    ruleHash="e"*64, clockSince2000UTC=mid)),
              ("membership", dict(player=1, name="Robin", durableIdentity=True, identityHash="c"*64)),
              ("membership", dict(player=2, name="Kai", durableIdentity=True, identityHash="d"*64))]
    if mode == "race":
        events.append(("race_finish", dict(player=1, route=route, time=7000, elapsedMsec=elapsed,
                       mapChecksum=45, movementHash="b"*64, entityOverrideHash="")))
    else:
        events.extend([("round_player", dict(player=1, round=1, damage=45, kills=1, deaths=0,
                       shots=3, hits=1, weapons=[dict(weapon=2, damage=45, shots=3, hits=1)])),
                       ("balance_swap",dict(players=[1,2],afterRound=1,time=25000)),
                       ("player_rank",dict(player=1,rated=True,rankBefore=1000,rankAfter=1020))])
    events.append(("match_end" if complete else "match_abort",
                   dict(matchId=mid, complete=complete, rankEligible=mode!="race", redScore=2, blueScore=1)))
    return events


def chain(mid, rows):
    previous = ""
    for number,(kind,data) in enumerate(rows, 1):
        raw = json.dumps(dict(schema=1,sequence=number,kind=kind,previous=previous,data=data),
                         separators=(",",":")).encode()
        previous = hashlib.sha256(raw).hexdigest()
        yield api.decode_event(raw[:-1]+b',"sha256":"'+previous.encode()+b'"}',mid)


class CommunityTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.path = Path(work.name)/"archive.db"
        self.db = api.open_db(self.path)
        self.addCleanup(self.db.close)
        api.initialize_db(self.db)
        api.initialize_db(self.db)

    def store(self, mid, rows):
        api.ingest(self.db,"arena",mid,list(chain(mid,rows)))

    def test_snapshot(self):
        for mid,mode,done,route,ms in [(1,"vamp",True,0,0),(2,"classic",True,0,0),
              (3,"race",True,0,3200),(4,"race",True,1,4100),(5,"race",False,0,100)]:
            for _ in range(2):
                self.store(mid,history(mid,mode,done,route,ms))
        self.store(6,history(6,"race",elapsed=1)[:-1])
        report = community.export(self.path,"arena",20)
        self.assertEqual(len(report["matches"]),4)
        self.assertEqual(len(report["rankPools"]),2)
        self.assertEqual(report["rankPools"][0]["results"],[dict(name="Robin",rating=1020)])
        self.assertEqual(report["matches"][-1]["dominantWeapons"],[2])
        self.assertEqual(report["matches"][-1]["swapAfterRound"],[1])
        self.assertNotIn("c"*64,json.dumps(report))
        self.assertEqual(sorted(c["results"][0]["elapsed_msec"] for c in report["raceCourses"]),[3200,4100])
        self.assertEqual(len(api.race_courses(self.db,"arena",10)),2)

    def test_invalid_ranks_are_atomic(self):
        for mid in range(1,8):
            rows = history(mid)
            if mid==1: rows.insert(-1,rows[-2])
            if mid==2: rows.insert(2,("membership",dict(rows[1][1],identityHash="a"*64)))
            if mid==3: rows[-1][1]["rankEligible"]=False
            if mid==4: rows[1][1]["durableIdentity"]=False
            if mid==5: rows[-2][1]["rankAfter"]=99999
            if mid==6: rows[-3][1]["players"]=[1,1]
            if mid==7: rows[-3][1]["players"]=[1,9]
            with self.subTest(mid=mid),self.assertRaises(api.ApiError):
                self.store(mid,rows)
        self.assertEqual(self.db.execute("SELECT count(*) FROM matches").fetchone()[0],0)

    def test_read_approval(self):
        digest = lambda x:hashlib.sha256(x.encode()).hexdigest()
        reader,writer = secrets.token_urlsafe(),secrets.token_urlsafe()
        path = self.path.with_suffix(".json")
        cfg = dict(writers={"arena":digest(writer)})
        path.write_text(json.dumps(dict(cfg,read_token_sha256=digest(writer))))
        with self.assertRaises(ValueError):
            api.load_credentials(path)
        for extra,token,allowed in [({},None,False),({"public_read":True},None,True),
                 ({"read_token_sha256":digest(reader)},writer,False),
                 ({"read_token_sha256":digest(reader)},reader,True)]:
            path.write_text(json.dumps(dict(cfg,**extra)))
            with api.StatsServer(("127.0.0.1",0),self.path,api.load_credentials(path)) as server:
                thread=threading.Thread(target=server.serve_forever,args=(0.01,))
                thread.start()
                conn=http.client.HTTPConnection(*server.server_address,timeout=3)
                try:
                    headers={"Authorization":"Bearer "+token} if token else {}
                    conn.request("GET","/v1/servers",headers=headers)
                    res=conn.getresponse()
                    self.assertIn(res.status, [200] if allowed else [401,403])
                    res.read()
                finally:
                    conn.close()
                    server.shutdown()
                    thread.join(3)


if __name__=="__main__":
    unittest.main()
