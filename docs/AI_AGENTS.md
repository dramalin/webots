# Driving Webots Robots with AI Agents

This document shows how to connect an AI agent to a Webots simulation. The main path lets Claude (an LLM) drive an e-puck through tool use; two side paths cover an MCP server for Claude Code and reinforcement learning with the bundled Gym sample. For the simulator and controller internals, see [ARCHITECTURE.md](ARCHITECTURE.md).

> **Status:** the code below has not been run yet. Device names, the Python controller API and the launcher behaviour were checked against this source tree; the open points are listed in [section 8](#8-limits-and-open-points).

## 1. Overview

A robot controller is a separate process. Once a robot's `controller` field is `<extern>`, any Python program can connect to it, read its sensors and command its actuators.

| Path | Who decides | Fits | Section |
| --- | --- | --- | --- |
| LLM agent (tool use) | Claude calls a tool per action | Natural-language tasks, high-level planning, reasoning over camera images | 3–5 |
| MCP server | Claude Code / Claude Desktop | Driving the simulation from a chat, debugging | 6 |
| Reinforcement learning (Gym) | A trained policy | Low-level continuous control, many repeated trials | 7 |

The simulation advances one `robot.step()` at a time. When the robot's `synchronization` field is `TRUE` (the e-puck default), the simulation waits while the controller does not call `step()`, so an LLM that thinks for several seconds never leaves the robot running unattended.

```mermaid
flowchart TB
  API["Claude API<br/>Messages API · tool use"]
  CODE["Claude Code / Desktop<br/>MCP client"]
  subgraph CTRL["extern controller process (one of the two)"]
    direction TB
    AGENT["agent.py<br/>your own tool-use loop"]
    MCP["mcp_server.py<br/>FastMCP · 4 tools"]
    TOOLS["robot_tools.py<br/>move · turn · read_distance_sensors · get_camera_png<br/>Robot() → libController"]
    AGENT --> TOOLS
    MCP --> TOOLS
  end
  SIM["Webots simulation<br/>e-puck, synchronization TRUE"]
  API <-->|"messages · tools · tool_result"| AGENT
  CODE <-->|"stdio · JSON-RPC"| MCP
  TOOLS <-->|"IPC socket · robot.step()"| SIM
```

## 2. Prerequisites

You need a built Webots, Python 3.10 or later, and Anthropic API credentials.

```bash
# 1. Build Webots (from the repository root)
make -j$(nproc)
export WEBOTS_HOME=$PWD

# 2. Python environment
python3 -m venv ~/.venvs/webots-agent
source ~/.venvs/webots-agent/bin/activate
pip install anthropic "mcp[cli]"   # mcp is only needed for section 6

# 3. API credentials (either one)
export ANTHROPIC_API_KEY=sk-ant-...
# or: ant auth login
```

On Linux, `webots-controller` starts a `.py` controller with `python3 -u` from `PATH` (`src/controller/launcher/webots_controller.c`), so activate the venv first or `anthropic` will not be found.

## 3. Step 1: set the world's controller to `<extern>`

Use the bundled `projects/robots/gctronic/e-puck/worlds/e-puck.wbt` and change the e-puck's controller from `"e-puck"` to `"<extern>"`. Work on a copy so the sample stays intact.

1. Create a project folder and copy the world: `mkdir -p ~/webots-agent/worlds && cp $WEBOTS_HOME/projects/robots/gctronic/e-puck/worlds/e-puck.wbt ~/webots-agent/worlds/`
2. In the copied `.wbt`, inside `E-puck { ... }`, change `controller "e-puck"` to `controller "<extern>"`. You can also do it in the scene tree and save the world.
3. All five `EXTERNPROTO` lines of this world are `webots://` URLs, so the copy loads from any folder.
4. Open the world: `$WEBOTS_HOME/webots ~/webots-agent/worlds/e-puck.wbt`. The e-puck stays still, waiting for an extern controller.

If the world has several `<extern>` robots, start the controller with `--robot-name=<name>`; if several Webots instances run, add `--port=<port>`. See `docs/guide/running-extern-robot-controllers.md`.

## 4. Step 2: the robot tool layer, `robot_tools.py`

This file wraps the e-puck in four plain Python methods shared by the agent loop and the MCP server. The device names (`left wheel motor`, `ps0` to `ps7`, `camera`) come from `projects/robots/gctronic/e-puck/protos/E-puck.proto`.

| Method | Does | Returns |
| --- | --- | --- |
| `move(distance_m)` | Drives straight, positive is forward | Text |
| `turn(angle_deg)` | Turns in place, positive is left (counter-clockwise) | Text |
| `read_distance_sensors()` | Reads the 8 infrared distance sensors | `{"ps0": 72.1, ...}` |
| `get_camera_png()` | Takes a picture with the front camera | PNG bytes |

```python
"""Wraps an e-puck in Webots as plain methods that an LLM agent can call as tools."""
import math
import os
import tempfile

from controller import Robot

WHEEL_RADIUS_M = 0.0205
AXLE_LENGTH_M = 0.052
DISTANCE_SENSOR_NAMES = [f"ps{index}" for index in range(8)]


class EpuckTools:
    def __init__(self):
        self.robot = Robot()
        self.time_step_ms = int(self.robot.getBasicTimeStep())
        self.left_motor = self.robot.getDevice("left wheel motor")
        self.right_motor = self.robot.getDevice("right wheel motor")
        for motor in (self.left_motor, self.right_motor):
            motor.setPosition(float("inf"))  # velocity control mode
            motor.setVelocity(0.0)
        self.max_speed = self.left_motor.getMaxVelocity()
        self.distance_sensors = [self.robot.getDevice(name) for name in DISTANCE_SENSOR_NAMES]
        for sensor in self.distance_sensors:
            sensor.enable(self.time_step_ms)
        self.camera = self.robot.getDevice("camera")
        self.camera.enable(self.time_step_ms)
        self._step_for(0.1)  # let every sensor produce a first reading

    def _step_for(self, seconds):
        step_count = max(1, round(seconds * 1000 / self.time_step_ms))
        for _ in range(step_count):
            if self.robot.step(self.time_step_ms) == -1:
                raise SystemExit("Webots closed the simulation")

    def _drive(self, left_speed, right_speed, seconds):
        self.left_motor.setVelocity(left_speed)
        self.right_motor.setVelocity(right_speed)
        self._step_for(seconds)
        self.left_motor.setVelocity(0.0)
        self.right_motor.setVelocity(0.0)
        self._step_for(0.1)  # settle before the next reading

    def move(self, distance_m):
        speed = 0.5 * self.max_speed
        direction = 1 if distance_m >= 0 else -1
        seconds = abs(distance_m) / (speed * WHEEL_RADIUS_M)
        self._drive(direction * speed, direction * speed, seconds)
        return f"moved {distance_m:+.3f} m"

    def turn(self, angle_deg):
        speed = 0.3 * self.max_speed
        wheel_arc_m = math.radians(abs(angle_deg)) * AXLE_LENGTH_M / 2
        seconds = wheel_arc_m / (speed * WHEEL_RADIUS_M)
        direction = 1 if angle_deg >= 0 else -1  # positive = counter-clockwise
        self._drive(-direction * speed, direction * speed, seconds)
        return f"turned {angle_deg:+.0f} degrees"

    def read_distance_sensors(self):
        return {
            name: round(sensor.getValue(), 1)
            for name, sensor in zip(DISTANCE_SENSOR_NAMES, self.distance_sensors)
        }

    def get_camera_png(self):
        file_descriptor, path = tempfile.mkstemp(suffix=".png")
        os.close(file_descriptor)
        try:
            if self.camera.saveImage(path, 100) != 0:
                raise RuntimeError("camera.saveImage failed")
            with open(path, "rb") as image_file:
                return image_file.read()
        finally:
            os.remove(path)
```

Distance and angle are open-loop estimates from wheel speed × time, so wheel slip or a collision adds error. For accurate positions, read the `left wheel sensor` / `right wheel sensor` position sensors and integrate odometry.

## 5. Step 3: the Claude agent loop, `agent.py`

`agent.py` declares the four methods as tools and runs a Messages API tool-use loop: whenever Claude answers with `tool_use`, it runs the tool and sends the result back, until Claude stops calling tools. Camera pictures go back as an image block inside the `tool_result`, so Claude sees them directly.

```python
"""Claude drives an e-puck in Webots through tool use. Start it with webots-controller."""
import base64
import json
import sys

import anthropic

from robot_tools import EpuckTools

MODEL = "claude-opus-5-5"
MAX_TURNS = 40
MAX_MOVE_M = 0.5

SYSTEM_PROMPT = """You control a small two-wheeled e-puck robot in a Webots simulation.
Distance sensors: ps0 and ps7 face forward (right and left of centre), ps1 and ps6 at 45 degrees,
ps2 and ps5 sideways, ps3 and ps4 backward. A higher value means a closer obstacle.
Check the sensors before you move and move at most 0.2 m at a time near obstacles.
When the task is done, say what you did in one or two sentences."""

TOOLS = [
    {
        "name": "move",
        "description": "Drive straight. Positive distance goes forward, negative goes backward. At most 0.5 m per call.",
        "input_schema": {
            "type": "object",
            "properties": {"distance_m": {"type": "number", "description": "Distance in metres."}},
            "required": ["distance_m"],
            "additionalProperties": False,
        },
        "strict": True,
    },
    {
        "name": "turn",
        "description": "Turn in place. Positive angle turns left (counter-clockwise), negative turns right.",
        "input_schema": {
            "type": "object",
            "properties": {"angle_deg": {"type": "number", "description": "Angle in degrees."}},
            "required": ["angle_deg"],
            "additionalProperties": False,
        },
        "strict": True,
    },
    {
        "name": "read_distance_sensors",
        "description": "Read the 8 infrared distance sensors ps0 to ps7. Higher value means closer obstacle.",
        "input_schema": {"type": "object", "properties": {}, "required": [], "additionalProperties": False},
        "strict": True,
    },
    {
        "name": "get_camera_image",
        "description": "Take a picture with the front camera.",
        "input_schema": {"type": "object", "properties": {}, "required": [], "additionalProperties": False},
        "strict": True,
    },
]


def run_tool(robot_tools, name, tool_input):
    if name == "move":
        distance_m = max(-MAX_MOVE_M, min(MAX_MOVE_M, tool_input["distance_m"]))
        return robot_tools.move(distance_m)
    if name == "turn":
        return robot_tools.turn(tool_input["angle_deg"])
    if name == "read_distance_sensors":
        return json.dumps(robot_tools.read_distance_sensors())
    if name == "get_camera_image":
        image_data = base64.standard_b64encode(robot_tools.get_camera_png()).decode("ascii")
        return [{"type": "image", "source": {"type": "base64", "media_type": "image/png", "data": image_data}}]
    raise ValueError(f"unknown tool: {name}")


def main():
    task = " ".join(sys.argv[1:]) or "Drive forward until you are close to a wall, then turn to face open space."
    robot_tools = EpuckTools()
    client = anthropic.Anthropic()
    messages = [{"role": "user", "content": task}]

    for _ in range(MAX_TURNS):
        response = client.beta.messages.create(
            model=MODEL,
            max_tokens=16000,
            system=SYSTEM_PROMPT,
            tools=TOOLS,
            messages=messages,
            output_config={"effort": "medium"},
            betas=["server-side-fallback-2026-07-01"],
            fallbacks="default",
        )
        messages.append({"role": "assistant", "content": response.content})

        if response.stop_reason == "refusal":
            print("Claude declined the request.")
            return
        if response.stop_reason != "tool_use":
            print("".join(block.text for block in response.content if block.type == "text"))
            return

        tool_results = []
        for block in response.content:
            if block.type != "tool_use":
                continue
            try:
                content = run_tool(robot_tools, block.name, block.input)
                is_error = False
            except (KeyError, ValueError, RuntimeError) as error:
                content = f"error: {error}"
                is_error = True
            print(f"[tool] {block.name}({json.dumps(block.input)})")
            tool_results.append(
                {"type": "tool_result", "tool_use_id": block.id, "content": content, "is_error": is_error}
            )
        messages.append({"role": "user", "content": tool_results})

    print(f"Stopped after {MAX_TURNS} turns without finishing.")


if __name__ == "__main__":
    main()
```

Run it with the world from step 1 open, inside the venv:

```bash
cd ~/webots-agent/controllers/agent   # robot_tools.py and agent.py in the same folder
$WEBOTS_HOME/webots-controller agent.py "Drive to the nearest wall, turn to face open space, then take a picture and describe it."
```

Notes on the settings:

- The default effort of `claude-opus-5-5` is `medium`; it is set explicitly here. Raise it to `high` for harder tasks.
- `fallbacks="default"`: when a safety classifier declines a request, the API reruns it on a fallback model. To drop it, remove `betas` and `fallbacks` and call `client.messages.create`.
- `MAX_TURNS` caps API spend; `MAX_MOVE_M` stops a single call from driving too far.
- Send the whole `response.content` back each turn (thinking blocks included), not just the text.

## 6. Step 4 (optional): an MCP server for Claude Code

Wrapping the same tools as an MCP server lets you say "move the robot forward 10 cm" in Claude Code or Claude Desktop without writing an agent loop. The server is itself the extern controller: it connects to Webots on start-up and only advances the simulation when a tool runs.

```python
"""MCP server that exposes an e-puck in Webots as tools. Started over stdio by an MCP client."""
import json

from mcp.server.fastmcp import FastMCP, Image

from robot_tools import EpuckTools

MAX_MOVE_M = 0.5

mcp = FastMCP("webots-epuck")
robot_tools = EpuckTools()


@mcp.tool()
def move(distance_m: float) -> str:
    """Drive straight. Positive goes forward, negative backward, at most 0.5 m per call."""
    return robot_tools.move(max(-MAX_MOVE_M, min(MAX_MOVE_M, distance_m)))


@mcp.tool()
def turn(angle_deg: float) -> str:
    """Turn in place. Positive turns left (counter-clockwise), negative turns right."""
    return robot_tools.turn(angle_deg)


@mcp.tool()
def read_distance_sensors() -> str:
    """Read the 8 infrared distance sensors ps0 to ps7. Higher value means closer obstacle."""
    return json.dumps(robot_tools.read_distance_sensors())


@mcp.tool()
def get_camera_image() -> Image:
    """Take a picture with the front camera."""
    return Image(data=robot_tools.get_camera_png(), format="png")


if __name__ == "__main__":
    mcp.run()
```

**Do not start this server with `webots-controller`.** The MCP stdio transport uses stdout as its JSON-RPC channel, and the launcher first prints "The started controller targets a local instance…" to stdout (`src/controller/launcher/webots_controller.c`), which breaks the protocol. Run the venv's Python directly and set two environment variables yourself:

- `WEBOTS_HOME`: the Python binding builds the path to `lib/controller/libController.so` from it (`lib/controller/python/controller/wb.py`).
- `PYTHONPATH=$WEBOTS_HOME/lib/controller/python`, so that `from controller import Robot` resolves.

Without `WEBOTS_CONTROLLER_URL`, libController connects to the most recently started Webots instance found under `/tmp/webots/<user>/`, then to its only `<extern>` robot (`src/controller/c/robot.c`). To pick a robot, add `-e WEBOTS_CONTROLLER_URL=<robot name>`. Register the server in Claude Code:

```bash
claude mcp add webots-epuck \
  -e WEBOTS_HOME=$HOME/prog/webots \
  -e PYTHONPATH=$HOME/prog/webots/lib/controller/python \
  -- $HOME/.venvs/webots-agent/bin/python $HOME/webots-agent/controllers/agent/mcp_server.py
```

Open the Webots world first, then Claude Code, which starts the MCP server and connects it to the robot. An `<extern>` robot accepts one controller at a time, so `agent.py` and the MCP server cannot drive the same robot at once.

## 7. Reinforcement learning: the `openai_gym` sample

To train an RL policy, start from the bundled `projects/samples/howto/openai_gym/`. It is a cart-pole sample: `OpenAIGymEnvironment` inherits both `Supervisor` and `gym.Env` and trains with PPO from stable-baselines3.

- World: `projects/samples/howto/openai_gym/worlds/openai_gym.wbt`
- Controller: `projects/samples/howto/openai_gym/controllers/openai_gym/openai_gym.py`
- Dependencies (versions pinned in the sample): `pip3 install numpy gym==0.21 stable_baselines3`
- `reset()` resets the simulation through the Supervisor; `step()` advances one step and returns observation, reward and done.

For your own robot, follow the same structure and rewrite the observation space, the action space and the reward. `gym==0.21` is old; new projects usually use Gymnasium, where `reset()` returns `(obs, info)` and `step()` returns five values.

The two paths combine: Claude plans at a high level (where to go, what to pick up) and calls a trained RL policy, wrapped as one tool, for low-level control.

## 8. Headless runs and WSL2

For training or batch agent runs, turning rendering off is much faster:

```bash
$WEBOTS_HOME/webots --batch --mode=fast --no-rendering --minimize --stdout --stderr world.wbt
# Machines without a display (CI, remote)
xvfb-run -a $WEBOTS_HOME/webots --batch --mode=fast --no-rendering world.wbt
```

- `--no-rendering` does not turn cameras off: a Camera still renders in an OpenGL context, so a headless machine still needs Xvfb.
- WSL2: the GUI shows through WSLg. If OpenGL fails, try `LIBGL_ALWAYS_SOFTWARE=true`, as CI does for the tests; it is slower.
- Webots and the controller must run as the same user, because the IPC sockets live in `/tmp/webots/<user>/`. To drive a Webots inside WSL from Windows, use `--protocol=tcp --ip-address=<ip>`.

## 9. Limits and open points

The code in this document has not been run yet. These points need a real run:

- [ ] The distance and angle error of the open-loop `move` / `turn`.
- [ ] Higher distance-sensor values mean closer obstacles on the e-puck, but the threshold for "about to hit" should be measured in your world and written into the system prompt.
- [ ] Whether the MCP server, run directly with Python rather than through the launcher, also needs `LD_LIBRARY_PATH`.
- [ ] Whether libController prints anything to stdout on connection, which would break MCP. So far only its error messages are confirmed to go to stderr.

Design limits:

- Each LLM call takes seconds, so this suits discrete "move, then look" control. Real-time closed loops (balancing, line following) belong in a regular controller or an RL policy.
- Every camera picture stays in the conversation history, so tokens add up over many turns. Lower `MAX_TURNS`, or take pictures only when needed.
- Simulated behaviour is not real-robot behaviour. On hardware, put the safety limits (speed, distance, emergency stop) in the tool layer, not only in the prompt.

## 10. References

Repository paths are relative to `WEBOTS_HOME`; the online guide is https://cyberbotics.com/doc/guide/ followed by the file name without `.md`.

| Topic | Document |
| --- | --- |
| Extern controllers and `webots-controller` | `docs/guide/running-extern-robot-controllers.md` |
| Controller basics and the `step()` loop | `docs/guide/controller-programming.md` |
| Python controllers | `docs/guide/using-python.md` |
| Supervisor (reset, reading and editing the world) | `docs/guide/supervisor-programming.md`, `docs/guide/tutorial-8-the-supervisor.md` |
| Command-line options | `docs/guide/starting-webots.md` |
| Remote and SSH runs | `docs/guide/starting-webots-remotely-ssh.md` |
| Gym sample description | `docs/guide/samples-howto.md` (`openai_gym` section) |
| e-puck device definitions | `projects/robots/gctronic/e-puck/protos/E-puck.proto` |
| Simulator architecture and controller protocol | [ARCHITECTURE.md](ARCHITECTURE.md) |
| Claude tool use | [Tool use overview](https://docs.claude.com/en/docs/agents-and-tools/tool-use/overview) |
| MCP | [modelcontextprotocol.io](https://modelcontextprotocol.io) |
| ROS 2 integration | [cyberbotics/webots_ros2](https://github.com/cyberbotics/webots_ros2) |
