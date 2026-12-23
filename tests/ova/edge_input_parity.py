"""Compile real GAME/CGAME Pmove against a deterministic convex-brush fixture.

No proprietary input or game assets. This is not QVM/live-WAN/QL-exact parity.
The output directory retains compiler logs, binaries, states and source hashes.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', default=os.environ.get('OVA_NATIVE_COMPILER') or shutil.which('gcc'))
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if not args.compiler:
        parser.error('GCC unavailable; specify --compiler. No test was run.')
    source = Path(__file__).resolve().parents[2]
    gamecode = source/'gamecode'
    args.output.mkdir(parents=True, exist_ok=False)
    fixture = Path(__file__).with_name('edge_input_fixture.c')
    dependencies = [gamecode/'code'/p for p in (
        'game/bg_slidemove.c', 'game/bg_misc.c', 'qcommon/q_shared.c', 'qcommon/q_math.c')]
    environment = dict(os.environ)
    environment['PATH'] = str(Path(args.compiler).resolve().parent) + os.pathsep + environment.get('PATH', '')
    report = {'scope': __doc__, 'source_commit': subprocess.check_output(
        ['git', '-C', str(source), 'rev-parse', 'HEAD'], text=True).strip(),
        'working_tree': subprocess.check_output(['git', '-C', str(source), 'status', '--porcelain'], text=True),
        'source_hashes': {str(p.relative_to(source)): digest(p) for p in sorted(
            (gamecode/'code').rglob('*')) if p.suffix in ('.c', '.h', '.inc')},
        'fixture_sha256': digest(fixture), 'runs': []}
    for fixture_name in ('edge_input_fixture.c', 'edge_contact_fixture.c', 'edge_terrain_fixture.c'):
        fixture = Path(__file__).with_name(fixture_name)
        outputs = []
        for vm in ('QAGAME', 'CGAME'):
            output = args.output/(fixture.stem+'-'+vm)
            output.mkdir()
            executable = output/('fixture.exe' if os.name == 'nt' else 'fixture')
            command = [args.compiler, '-std=gnu89', '-UNDEBUG', '-D'+vm, '-O2', '-ffp-contract=off',
                       '-I'+str(gamecode/'code/game'), '-I'+str(gamecode/'code/qcommon'),
                       str(fixture), *map(str, dependencies), '-o', str(executable)]
            if os.name != 'nt':
                command.append('-lm')
            with (output/'compiler.log').open('wb') as log:
                subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, env=environment, check=True)
            with (output/'stderr.log').open('wb') as log:
                data = subprocess.check_output([str(executable)], stderr=log, env=environment)
                repeated = subprocess.check_output([str(executable)], stderr=log, env=environment)
            (output/'states.txt').write_bytes(data)
            if data != repeated:
                raise AssertionError(vm+' repeated run differs; evidence retained')
            outputs.append(data)
            report['runs'].append({'vm': vm, 'fixture': fixture.name,
                                  'fixture_sha256': digest(fixture),
                                  'geometry_sha256': digest(fixture.with_name('edge_geometry_fixture.h')),
                                  'command': command, 'binary_sha256': digest(executable),
                                  'states_sha256': digest(output/'states.txt'), 'repeat_identical': True})
        if outputs[0] != outputs[1]:
            raise AssertionError(fixture_name+' GAME/CGAME differ; evidence retained')
        print(outputs[0].decode(), end='')
    report['status'] = 'COMPONENT PASS'
    report['game_cgame_byte_identical'] = True
    (args.output/'RESULT.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf8')
    print('GAME/CGAME and repeated runs byte-identical. Native component scope only.')


if __name__ == '__main__':
    main()
