#!/usr/bin/env python3

# Copyright 1996-2024 Cyberbotics Ltd.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     https://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Time a fixed number of simulation steps of every benchmark world in fast mode and report the median."""

import argparse
import json
import os
import statistics
import subprocess
import sys
import time

DIRECTORY = os.path.dirname(os.path.abspath(__file__))
WEBOTS_HOME = os.environ.get('WEBOTS_HOME', os.path.abspath(os.path.join(DIRECTORY, '..', '..')))
WORLDS = ['chain_40', 'box_pile_300', 'sensors', 'proto_heavy_500']


def run_once(world, steps):
    environment = dict(os.environ, BENCHMARK_STEPS=str(steps), LIBGL_ALWAYS_SOFTWARE='true')
    command = ['xvfb-run', '-a', os.path.join(WEBOTS_HOME, 'webots'), '--mode=fast', '--batch', '--stdout', '--stderr',
               '--minimize', '--no-rendering', os.path.join(DIRECTORY, 'worlds', world + '.wbt')]
    start = time.perf_counter()
    result = subprocess.run(command, env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    elapsed = (time.perf_counter() - start) * 1000.0
    if result.returncode != 0:
        sys.exit('%s failed with exit code %d:\n%s' % (world, result.returncode, result.stdout))
    return elapsed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--worlds', nargs='+', default=WORLDS, choices=WORLDS)
    parser.add_argument('--steps', type=int, default=2000)
    parser.add_argument('--repeat', type=int, default=5)
    parser.add_argument('--json', help='write the timings to this file')
    arguments = parser.parse_args()

    results = {}
    for world in arguments.worlds:
        runs = [run_once(world, arguments.steps) for _ in range(arguments.repeat)]
        results[world] = {'median_ms': statistics.median(runs), 'min_ms': min(runs), 'runs': runs}
        print('%s median_ms=%.1f min_ms=%.1f spread=%.1f%%' %
              (world, results[world]['median_ms'], results[world]['min_ms'], (max(runs) / min(runs) - 1.0) * 100.0))
    if arguments.json:
        with open(arguments.json, 'w') as file:
            json.dump(results, file, indent=2)


if __name__ == '__main__':
    main()
