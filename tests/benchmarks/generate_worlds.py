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

"""Generate the benchmark worlds. Each world stresses one suspect of the performance review."""

import os

WORLD_DIRECTORY = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'worlds')
HEADER = '#VRML_SIM R2025a utf8\n\n'
ROBOT = '''Robot {
  supervisor TRUE
  controller "benchmark_quit"
  controllerArgs ["%s"]
  children [
%s  ]
}
'''


def box(size, color='0.8 0.4 0.1'):
    return ('Shape { appearance PBRAppearance { baseColor %s roughness 1 metalness 0 } geometry Box { size %s } }'
            % (color, size))


def write_world(name, content):
    with open(os.path.join(WORLD_DIRECTORY, name + '.wbt'), 'w') as file:
        file.write(HEADER + content)


def chain_link(index, count):
    """One link of the serial chain: a hinge joint carrying a solid, which carries the next link."""
    next_link = chain_link(index + 1, count) if index + 1 < count else ''
    return '''HingeJoint {
  jointParameters HingeJointParameters { axis 0 0 1 anchor 0.2 0 0 }
  device [ RotationalMotor { name "motor_%d" maxTorque 100 } ]
  endPoint Solid {
    translation 0.2 0 0
    children [
      Pose { translation 0.1 0 0 children [ %s ] }
      %s
    ]
    boundingObject Pose { translation 0.1 0 0 children [ Box { size 0.2 0.1 0.1 } ] }
    physics Physics { density 2000 }
  }
}''' % (index, box('0.2 0.1 0.1'), next_link)


def generate_chain(count):
    write_world('chain_%d' % count, '''WorldInfo { basicTimeStep 8 }
Viewpoint { position 0 0 12 }
%s''' % (ROBOT % ('', '    ' + chain_link(0, count) + '\n')))


def generate_box_pile(count):
    boxes = []
    for index in range(count):
        column, row, layer = index % 10, (index // 10) % 10, index // 100
        boxes.append('''DEF box_%d Solid {
  translation %f %f %f
  name "box_%d"
  contactMaterial "%s"
  children [ %s ]
  boundingObject Box { size 0.2 0.2 0.2 }
  physics Physics { density 500 }
}''' % (index, column * 0.4 - 2, row * 0.4 - 2, 0.4 + layer * 0.4, index, 'abc'[index % 3], box('0.2 0.2 0.2')))
    write_world('box_pile_%d' % count, '''WorldInfo {
  basicTimeStep 8
  contactProperties [
    ContactProperties { material1 "a" material2 "b" coulombFriction [ 0.5 ] }
    ContactProperties { material1 "b" material2 "c" coulombFriction [ 0.6 ] }
    ContactProperties { material1 "a" material2 "c" coulombFriction [ 0.7 ] }
  ]
}
Viewpoint { position 0 -8 6 orientation 1 0 0 0.9 }
Solid {
  translation 0 0 -0.1
  children [ %s ]
  boundingObject Box { size 10 10 0.2 }
}
%s
%s''' % (box('10 10 0.2', '0.3 0.3 0.3'), '\n'.join(boxes), ROBOT % ('dump', '')))


def generate_sensors():
    devices = []
    for index in range(4):
        devices.append('    Camera { name "camera_%d" width 640 height 480 rotation 0 0 1 %f }\n' % (index, index * 1.5708))
    devices.append('    Camera { name "camera_spherical" width 640 height 480 projection "spherical" fieldOfView 4.71 }\n')
    devices.append('    Lidar { name "lidar" numberOfLayers 4 horizontalResolution 1024 fieldOfView 6.28 '
                   'verticalFieldOfView 0.4 }\n')
    scene = []
    for index in range(150):
        scene.append('''Solid {
  translation %f %f 0.1
  name "scene_%d"
  children [ %s ]
  boundingObject Box { size 0.2 0.2 0.2 }
}''' % ((index % 15) * 1.0 - 7, (index // 15) * 1.0 - 5, index, box('0.2 0.2 0.2')))
    write_world('sensors', '''WorldInfo { basicTimeStep 8 }
Viewpoint { position 0 0 10 }
%s
%s''' % ('\n'.join(scene), ROBOT % ('', ''.join(devices))))


def generate_proto_heavy(count):
    proto = 'webots://projects/objects/factory/containers/protos/WoodenBox.proto'
    instances = ['WoodenBox { translation %f %f 0.3 name "wooden box %d" }' % ((i % 25) * 0.8, (i // 25) * 0.8, i)
                 for i in range(count)]
    write_world('proto_heavy_%d' % count, '''EXTERNPROTO "%s"

WorldInfo { basicTimeStep 8 }
Viewpoint { position 10 -10 10 }
%s
%s''' % (proto, '\n'.join(instances), ROBOT % ('one-step', '')))


if __name__ == '__main__':
    os.makedirs(WORLD_DIRECTORY, exist_ok=True)
    generate_chain(40)
    generate_box_pile(300)
    generate_sensors()
    generate_proto_heavy(500)
