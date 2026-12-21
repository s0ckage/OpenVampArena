from math import cos, radians, sin
from pathlib import Path
from struct import pack_into
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch
from zipfile import ZipFile
import json
import subprocess
import unittest
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'src'))
from map_similarity import (DUO_HISTORY_LIMIT, EXACT_HISTORY_LIMIT, GRID, HISTORY_LIMIT,
                            MapHistory, SimilarMapError, arena_distance, race_distance, race_signature)
from server_worker import build_job, run, sha, write_receipt


class MapSimilarityTests(unittest.TestCase):
    def test_dedicated_worker_owns_its_profile_queue_until_closed(self):
        worker_dir = Path(__file__).resolve().parents[1] / 'src'
        with TemporaryDirectory() as temp, TemporaryDirectory() as other:
            game, second_game = Path(temp), Path(other)
            script = (
                'import sys; from pathlib import Path; import server_worker; '
                'server_worker.serve_requests = lambda *args: print("acquired"); '
                'server_worker.run(Path(sys.argv[1]), None)'
            )

            def contender(profile):
                return subprocess.run([sys.executable, '-c', script, str(profile)],
                                      cwd=worker_dir, capture_output=True, text=True, timeout=10)

            def compare(_game, _queue, _compiler):
                same_queue = contender(game)
                self.assertEqual(same_queue.returncode, 1)
                self.assertIn('already serves this profile', same_queue.stderr)
                self.assertNotIn('acquired', same_queue.stdout)
                another_queue = contender(second_game)
                self.assertEqual(another_queue.returncode, 0, another_queue.stderr)
                self.assertIn('acquired', another_queue.stdout)

            with patch('server_worker.serve_requests', side_effect=compare):
                run(game, None)
            next_owner = contender(game)
            self.assertEqual(next_owner.returncode, 0, next_owner.stderr)
            self.assertIn('acquired', next_owner.stdout)

    def test_worker_receipt_survives_a_brief_windows_read_lock(self):
        with TemporaryDirectory() as temp:
            receipt = Path(temp) / 'progress'
            receipt.write_text('old\n', encoding='ascii')
            replace = Path.replace
            busy = PermissionError('previous file is still open')
            busy.winerror = 5
            attempts = []

            def replace_when_ready(path, target):
                attempts.append(path)
                if len(attempts) <= 2:
                    raise busy
                return replace(path, target)

            with patch.object(Path, 'replace', replace_when_ready), patch('server_worker.time.sleep'):
                write_receipt(receipt, 'new\n')
            self.assertEqual(len(attempts), 3)
            self.assertEqual(receipt.read_text(encoding='ascii'), 'new\n')
            self.assertFalse(receipt.with_suffix('.tmp').exists())

            with patch.object(Path, 'replace', side_effect=busy) as blocked, patch('server_worker.time.sleep'):
                with self.assertRaises(PermissionError):
                    write_receipt(receipt, 'unpublished\n')
            self.assertEqual(blocked.call_count, 6)
            self.assertEqual(receipt.read_text(encoding='ascii'), 'new\n')
            self.assertFalse(receipt.with_suffix('.tmp').exists())

    def test_rotating_arena_does_not_make_a_new_layout(self):
        left = dict(cells=[(2, 3, 0), (3, 3, 0), (2, 4, 1)],
                    links=[((2, 3, 0), (3, 3, 0))], dimensions=(1000, 1400))
        turn = lambda p: (p[1], GRID-1-p[0], p[2])
        right = dict(cells=[turn(p) for p in left['cells']],
                     links=[list(map(turn, link)) for link in left['links']],
                     dimensions=left['dimensions'][::-1])
        self.assertEqual(arena_distance(left, right), 0.)
        right['links'].clear()
        self.assertGreater(arena_distance(left, right), .16)

    def test_mirrored_race_and_changed_elevation(self):
        left = dict(line=[(i/32, i/64, 0, .1, .1) for i in range(33)], length=8192)
        reflected = dict(line=[(-x, y, z, w, -b) for x, y, z, w, b in left['line']], length=8192)
        climbed = dict(line=[(-x, y, x/8, w, -b) for x, y, z, w, b in left['line']], length=8192)
        self.assertEqual(race_distance(left, reflected), 0.)
        self.assertGreater(race_distance(left, climbed), .036)

    def test_race_heading_uses_course_degrees_from_positive_y(self):
        stations = [dict(x=x, y=y, z=z, heading=0, s=distance, width=432, bank=bank)
                    for x, y, z, distance, bank in
                    ((0, 0, 0, 0, 0), (0, 850, 80, 860, -.1),
                     (190, 1280, 70, 1350, .1), (300, 1850, 120, 1950, 0))]
        angle = radians(37)
        oriented = [{**node, 'x': 800 + cos(angle)*node['x'] + sin(angle)*node['y'],
                     'y': 400 - sin(angle)*node['x'] + cos(angle)*node['y'],
                     'heading': 37} for node in stations]
        for nodes in (stations, oriented):
            candidate = race_signature(SimpleNamespace(metadata={'centerline': nodes}))
            if nodes is stations:
                original = candidate
            else:
                self.assertEqual(original, candidate)
        doubled_back = dict(line=[(x, -y, z, width, bank)
                                  for x, y, z, width, bank in original['line']],
                            length=original['length'])
        self.assertGreater(race_distance(original, doubled_back), .036)

    def test_older_exact_layouts_are_remembered_in_the_same_category(self):
        signature = dict(cells=[(2, 3, 0)], links=[], dimensions=(1000, 1000))
        recent_code = '43210000000102'
        with TemporaryDirectory() as temp:
            file = Path(temp) / 'history.json'
            older_code = '43210000000101'
            MapHistory(file, older_code).remember(older_code, signature)
            with self.assertRaisesRegex(SimilarMapError, older_code):
                MapHistory(file, recent_code).check(recent_code, signature)
            MapHistory(file, '43220000000102').check('43220000000102', signature)
            for i in range(HISTORY_LIMIT):
                code = f'4321{i+200:010d}'
                MapHistory(file, code).remember(code, dict(signature, cells=[(i, 0, 0)]))
            mirrored = dict(signature, cells=[(GRID-3, 3, 0)])
            with self.assertRaisesRegex(SimilarMapError, older_code):
                MapHistory(file, recent_code).check(recent_code, mirrored)
            MapHistory(file, recent_code).check(recent_code, dict(signature, dimensions=(980, 1000)))
            for i in range(HISTORY_LIMIT, EXACT_HISTORY_LIMIT):
                code = f'4321{i+200:010d}'
                MapHistory(file, code).remember(code, dict(signature, cells=[(0, 0, i)]))
            MapHistory(file, recent_code).check(recent_code, signature)
            saved = json.loads(file.read_text())
            self.assertEqual(len(saved['categories']['elimination:1']), HISTORY_LIMIT)
            self.assertEqual(len(saved['fingerprints']['elimination:1']), EXACT_HISTORY_LIMIT)

    def test_duo_keeps_full_signatures_from_legacy_history(self):
        oldest = '54220000000101'
        code = '59220000000130'
        signature = dict(cells=[(2, 3, 0)], links=[], dimensions=(1000, 1000))
        with TemporaryDirectory() as temp:
            file = Path(temp) / 'history.json'
            legacy = dict(version=1, categories={'elimination:2': [dict(id=oldest, signature=signature)]})
            file.write_text(json.dumps(legacy))
            for i in range(HISTORY_LIMIT):
                MapHistory(file, code).remember(code, dict(signature, cells=[(i, 0, 1)]))
            near = dict(signature, dimensions=(980, 1000))
            with self.assertRaisesRegex(SimilarMapError, oldest):
                MapHistory(file, code).check(code, near)
            for i in range(HISTORY_LIMIT, DUO_HISTORY_LIMIT):
                MapHistory(file, code).remember(code, dict(signature, cells=[(i, 0, 1)]))
            MapHistory(file, code).check(code, near)

    def test_older_race_geometry_is_canonical_across_a_mirror(self):
        signature = dict(line=[(i/32, i/64, 0, .1, .1) for i in range(33)], length=8192)
        reflected = dict(line=[(-x, y, z, w, -b) for x, y, z, w, b in signature['line']], length=8192)
        older, code = '46110000000101', '46110000000102'
        with TemporaryDirectory() as temp:
            file = Path(temp) / 'history.json'
            MapHistory(file, older).remember(older, signature)
            for i in range(HISTORY_LIMIT):
                previous = f'4611{i+200:010d}'
                MapHistory(file, previous).remember(previous, dict(signature, length=18000+i))
            with self.assertRaisesRegex(SimilarMapError, older):
                MapHistory(file, code).check(code, reflected)

    def test_worker_records_only_published_geometry(self):
        code = '43210000000101'
        name = 'ova_gen_' + code
        signature = dict(cells=[(2, 3, 0)], links=[], dimensions=(1000, 1000))

        def build_fixture(mode, options, work, *, source_check, **kwargs):
            source_check(None)
            package = work / f'{name}.pk3'
            with ZipFile(package, 'w') as out:
                out.writestr(f'maps/{name}.bsp', b'fixture geometry')
            return work, {'pk3_sha256': sha(package)}

        with TemporaryDirectory() as temp:
            game = Path(temp)
            queue = game / 'mapgen'
            queue.mkdir()
            (queue / 'random-request').write_bytes((code + '\n').encode('ascii'))
            history = queue / 'structure-history.json'
            with patch('server_worker.build', side_effect=build_fixture), \
                    patch('server_worker.map_signature', return_value=signature):
                with patch('server_worker.keep_existing_package', side_effect=ValueError('different BSP')):
                    with self.assertRaisesRegex(ValueError, 'different BSP'):
                        build_job(game, code, None)
                self.assertFalse(history.exists())

                with patch.object(MapHistory, 'remember', side_effect=OSError('history is read-only')):
                    expected = build_job(game, code, None)
                package = game / f'map_{name}.pk3'
                self.assertEqual(sha(package), expected)
                self.assertFalse(history.exists())
                self.assertFalse((queue / 'explicit-packages').exists())

    def test_stopped_worker_reports_claimed_job_without_replacing_finished_receipt(self):
        from start_server import report_stopped_worker

        with TemporaryDirectory() as temp:
            queue = Path(temp)
            code = '52270000000124'
            working, receipt = queue / 'working', queue / 'receipt'
            report_stopped_worker(queue)
            self.assertFalse(receipt.exists())

            working.write_text(code + '\n')
            report_stopped_worker(queue)
            self.assertEqual(receipt.read_text(), code + ' FAIL\n')
            self.assertFalse(working.exists())

            passed = code + ' PASS ' + '1' * 64 + '\n'
            working.write_text(code + '\n')
            receipt.write_text(passed)
            report_stopped_worker(queue)
            self.assertEqual(receipt.read_text(), passed)
            self.assertFalse(working.exists())

    def test_inconsistent_compiler_package_is_never_published(self):
        code = '52270000000124'
        name = 'ova_gen_' + code

        for issue, message in (('partial output', 'could not be read'),
                               ('missing map', 'archive validation'),
                               ('changed hash', 'checksum changed')):
            with self.subTest(issue=issue), TemporaryDirectory() as temp:
                game = Path(temp)
                (game / 'mapgen').mkdir()

                def build_fixture(mode, options, work, **kwargs):
                    package = work / f'{name}.pk3'
                    if issue == 'partial output':
                        package.write_bytes(b'')
                    else:
                        with ZipFile(package, 'w') as archive:
                            archive.writestr(f'maps/{name}.bsp' if issue == 'changed hash' else 'README', b'')
                    digest = '0' * 64 if issue == 'changed hash' else sha(package)
                    return work, {'pk3_sha256': digest}

                with patch('server_worker.build', side_effect=build_fixture):
                    with self.assertRaisesRegex(ValueError, message):
                        build_job(game, code, None)
                self.assertFalse((game / f'map_{name}.pk3').exists())

    def test_worker_limits_expanded_packages_before_reading_members(self):
        code = '59220000000130'
        name = 'ova_gen_' + code

        def build_fixture(mode, options, work, **kwargs):
            pkg = work / (name + '.pk3')
            with ZipFile(pkg, 'w') as archive:
                archive.writestr(f'maps/{name}.bsp', bytes(64))
                archive.writestr('scripts/fixture.shader', bytes(64))
            return work, {'pk3_sha256': sha(pkg)}

        with TemporaryDirectory() as temp:
            game = Path(temp)
            (game / 'mapgen').mkdir()
            with patch('server_worker.build', side_effect=build_fixture), \
                    patch('server_worker.MAX_PACKAGE_UNPACKED', 100), \
                    patch('server_worker.ZipFile.testzip') as read_members:
                with self.assertRaisesRegex(ValueError, 'expansion limits'):
                    build_job(game, code, None)
            read_members.assert_not_called()
            self.assertFalse((game / f'map_{name}.pk3').exists())

    def test_explicit_package_survives_map_rotation(self):
        code = '52270000000124'
        name = 'ova_gen_' + code
        world = b'worldspawn'
        lighting = b'first light bake'

        def build_fixture(mode, options, work, **kwargs):
            bsp = bytearray(b'IBSP.\0\0\0' + bytes(136))
            pack_into('<II', bsp, 8, len(bsp), len(world))
            bsp.extend(world)
            pack_into('<II', bsp, 8 + 14 * 8, len(bsp), len(lighting))
            bsp.extend(lighting)
            package = work / f'{name}.pk3'
            with ZipFile(package, 'w') as out:
                out.writestr(f'maps/{name}.bsp', bsp)
            return work, {'pk3_sha256': sha(package)}

        with TemporaryDirectory() as temp, patch('server_worker.build', side_effect=build_fixture):
            game = Path(temp)
            queue = game / 'mapgen'
            queue.mkdir()
            original = build_job(game, code, None)
            package = game / f'map_{name}.pk3'
            cached = queue / 'explicit-packages' / package.name
            self.assertEqual(sha(cached), original)

            package.unlink()
            lighting = b'second light bake'
            self.assertEqual(build_job(game, code, None), original)
            self.assertEqual(sha(package), original)

            package.unlink()
            world = b'changed collision'
            with self.assertRaisesRegex(ValueError, 'different validated collision geometry'):
                build_job(game, code, None)
            self.assertFalse(package.exists())
            self.assertEqual(sha(cached), original)
