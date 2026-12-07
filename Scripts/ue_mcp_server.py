"""Local stdio MCP Server bridging Antigravity to Unreal Engine 5.8 Python Remote Execution."""

from __future__ import annotations

import atexit
import json
import logging
import os
import sys
import time
from typing import Any

# Route all logging to stderr so stdout stays strictly valid single-line JSON-RPC.
logging.basicConfig(stream=sys.stderr, level=logging.WARNING, format="[ue_mcp] %(levelname)s: %(message)s")
logger = logging.getLogger("ue_mcp_server")

if hasattr(sys.stdin, "reconfigure"):
    sys.stdin.reconfigure(encoding="utf-8")
if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8")

DEFAULT_UE_PYTHON_REMOTE_DIR = (
    r"D:\Epic Games\UE_5.8\Engine\Plugins\Experimental\PythonScriptPlugin\Content\Python"
)
RESULT_MARKER = "MCP_JSON_RESULT:"

TOOLS_SPEC: list[dict[str, Any]] = [
    {
        "name": "ue_ping",
        "description": "Discover running Unreal Editor instances with Python Remote Execution enabled and verify connection.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "timeout_seconds": {
                    "type": "number",
                    "description": "Seconds to wait for UDP multicast node discovery (default 2.0).",
                    "default": 2.0,
                }
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "ue_execute_python",
        "description": "Execute Python code inside the connected Unreal Editor instance.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "code": {
                    "type": "string",
                    "description": "Python code string to run inside Unreal Editor.",
                },
                "exec_mode": {
                    "type": "string",
                    "enum": ["ExecuteFile", "ExecuteStatement", "EvaluateStatement"],
                    "description": "Execution mode for UE PythonScriptPlugin (default ExecuteFile).",
                    "default": "ExecuteFile",
                },
            },
            "required": ["code"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ue_list_assets",
        "description": "List assets under a UE Content path with optional name and class filters.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "path": {
                    "type": "string",
                    "description": "UE root package path (default '/Game').",
                    "default": "/Game",
                },
                "name_contains": {
                    "type": "string",
                    "description": "Optional case-insensitive substring filter on asset path.",
                },
                "class_filter": {
                    "type": "string",
                    "description": "Optional asset class name filter (e.g., 'AnimSequence', 'SkeletalMesh').",
                },
                "max_results": {
                    "type": "integer",
                    "description": "Maximum number of returned assets (default 100).",
                    "default": 100,
                },
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "ue_get_asset_info",
        "description": "Inspect metadata of a UE asset (type, skeleton, AnimSequence root motion/curves, or SkeletalMesh sockets).",
        "inputSchema": {
            "type": "object",
            "properties": {
                "asset_path": {
                    "type": "string",
                    "description": "UE asset path, e.g. '/Game/FreeSampleAnimationSet/Animations/StorageUnitsSet/Mannequin/LockerSingleKnob/Idle/A_LockerSingleKnob_100cm_Open_R'.",
                }
            },
            "required": ["asset_path"],
            "additionalProperties": False,
        },
    },
    {
        "name": "ue_list_level_actors",
        "description": "List actors in the current Unreal Editor level with optional class and label filters.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "class_filter": {
                    "type": "string",
                    "description": "Optional case-insensitive substring filter on actor class name.",
                },
                "label_contains": {
                    "type": "string",
                    "description": "Optional case-insensitive substring filter on actor label.",
                },
            },
            "additionalProperties": False,
        },
    },
]


def _load_remote_execution_module() -> Any:
    """Import UE's remote_execution module from UE_PYTHON_REMOTE_DIR."""
    remote_dir = os.environ.get("UE_PYTHON_REMOTE_DIR", DEFAULT_UE_PYTHON_REMOTE_DIR)
    if remote_dir not in sys.path:
        sys.path.insert(0, remote_dir)
    import remote_execution  # type: ignore

    return remote_execution


def _parse_host_port(value: str | None, default_host: str, default_port: int) -> tuple[str, int]:
    if not value:
        return (default_host, default_port)
    host, _, port_str = value.partition(":")
    return (host.strip() or default_host, int(port_str) if port_str else default_port)


class UEBridge:
    """Manages lazy discovery and TCP command channel to Unreal Editor."""

    def __init__(self) -> None:
        self._remote_exec_mod: Any = None
        self._remote_exec: Any = None
        self._connected_node_id: str | None = None
        self._connected_node_info: dict[str, Any] | None = None

    def _build_config(self, mod: Any) -> Any:
        config = mod.RemoteExecutionConfig()
        config.multicast_ttl = int(os.environ.get("UE_REMOTE_MULTICAST_TTL", "0"))
        config.multicast_group_endpoint = _parse_host_port(
            os.environ.get("UE_REMOTE_MULTICAST_GROUP"), "239.0.0.1", 6766
        )
        config.multicast_bind_address = os.environ.get("UE_REMOTE_MULTICAST_BIND", "127.0.0.1")
        config.command_endpoint = _parse_host_port(
            os.environ.get("UE_REMOTE_COMMAND_ENDPOINT"), "127.0.0.1", 6776
        )
        return config

    def _ensure_started(self) -> None:
        if self._remote_exec_mod is None:
            self._remote_exec_mod = _load_remote_execution_module()
        if self._remote_exec is None:
            config = self._build_config(self._remote_exec_mod)
            self._remote_exec = self._remote_exec_mod.RemoteExecution(config)
            self._remote_exec.start()

    def discover_nodes(self, timeout_seconds: float = 2.0) -> list[dict[str, Any]]:
        """Start multicast discovery and wait up to timeout_seconds for UE nodes."""
        self._ensure_started()
        deadline = time.monotonic() + max(0.2, float(timeout_seconds))
        while time.monotonic() < deadline:
            nodes = self._remote_exec.remote_nodes
            if nodes:
                return nodes
            time.sleep(0.1)
        return self._remote_exec.remote_nodes

    @staticmethod
    def _pick_preferred_node(nodes: list[dict[str, Any]]) -> dict[str, Any]:
        for node in nodes:
            if str(node.get("project_name", "")).upper() == "FARBOUND":
                return node
        return nodes[0]

    def ensure_connected(self, timeout_seconds: float = 2.5) -> dict[str, Any]:
        """Ensure an active TCP command connection to a UE Editor node."""
        self._ensure_started()
        if self._remote_exec.has_command_connection() and self._connected_node_info is not None:
            return self._connected_node_info

        nodes = self.discover_nodes(timeout_seconds=timeout_seconds)
        if not nodes:
            raise RuntimeError(
                "未发现启用了 Python Remote Execution 的 Unreal Editor 实例。"
                "请在 UE 编辑器中打开 Project Settings -> Plugins -> Python，勾选 'Enable Remote Execution?' 后重试。"
            )

        target = self._pick_preferred_node(nodes)
        node_id = target["node_id"]
        self._remote_exec.open_command_connection(node_id)
        self._connected_node_id = node_id
        self._connected_node_info = target
        return target

    def reset(self) -> None:
        """Close command and broadcast sockets cleanly."""
        if self._remote_exec is not None:
            try:
                self._remote_exec.stop()
            except Exception as exc:
                logger.debug("Error stopping remote_exec: %s", exc)
            self._remote_exec = None
        self._connected_node_id = None
        self._connected_node_info = None

    def run_python(self, code: str, exec_mode: str = "ExecuteFile") -> dict[str, Any]:
        """Execute Python inside UE Editor, reconnecting once if the socket dropped."""
        last_error: Exception | None = None
        for attempt in range(2):
            try:
                self.ensure_connected(timeout_seconds=2.5)
                return self._remote_exec.run_command(
                    code,
                    unattended=True,
                    exec_mode=exec_mode,
                    raise_on_failure=False,
                )
            except (OSError, RuntimeError) as exc:
                last_error = exc
                # If discovery found no nodes at all, retrying immediately won't help.
                if "未发现启用了 Python Remote Execution" in str(exc):
                    raise
                if attempt == 0:
                    logger.warning("Command failed (%s), reconnecting once...", exc)
                    self.reset()
                    continue
                raise
        assert last_error is not None
        raise last_error


_bridge = UEBridge()
atexit.register(_bridge.reset)


def _extract_marked_json(command_data: dict[str, Any]) -> Any:
    """Extract JSON payload emitted with RESULT_MARKER from UE command output/result."""
    if not command_data.get("success", False):
        raise RuntimeError(f"UE Python execution failed: {command_data.get('result')}")

    candidates: list[str] = []
    for item in command_data.get("output") or []:
        if isinstance(item, dict) and "output" in item:
            candidates.append(str(item["output"]))
        else:
            candidates.append(str(item))
    if command_data.get("result") is not None:
        candidates.append(str(command_data["result"]))

    for text in candidates:
        for line in text.splitlines():
            if RESULT_MARKER in line:
                payload = line.split(RESULT_MARKER, 1)[1].strip()
                return json.loads(payload)

    raise RuntimeError(f"UE Python did not emit {RESULT_MARKER}. Raw response: {json.dumps(command_data, ensure_ascii=False)}")


def _handle_ue_ping(args: dict[str, Any]) -> dict[str, Any]:
    timeout_seconds = float(args.get("timeout_seconds", 2.0))
    try:
        nodes = _bridge.discover_nodes(timeout_seconds=timeout_seconds)
    except OSError as exc:
        return {
            "connected": False,
            "nodes": [],
            "error": f"UDP/TCP 通信端口异常（可能被占用或防火墙拦截）: {exc}",
        }

    if not nodes:
        return {
            "connected": False,
            "nodes": [],
            "message": (
                "未发现启用了 Python Remote Execution 的 Unreal Editor 实例。"
                "请在 UE 5.8 中打开 Project Settings -> Plugins -> Python，勾选 'Enable Remote Execution?'（或重启编辑器加载 DefaultEngine.ini）。"
            ),
        }

    try:
        connected_node = _bridge.ensure_connected(timeout_seconds=timeout_seconds)
        return {
            "connected": True,
            "connected_node": connected_node,
            "nodes": nodes,
        }
    except Exception as exc:
        return {
            "connected": False,
            "nodes": nodes,
            "error": str(exc),
        }


def _handle_ue_execute_python(args: dict[str, Any]) -> dict[str, Any]:
    code = str(args["code"])
    exec_mode = str(args.get("exec_mode", "ExecuteFile"))
    return _bridge.run_python(code, exec_mode=exec_mode)


def _handle_ue_list_assets(args: dict[str, Any]) -> Any:
    path = str(args.get("path", "/Game"))
    name_contains = args.get("name_contains") or ""
    class_filter = args.get("class_filter") or ""
    max_results = int(args.get("max_results", 100))

    remote_code = f"""
import json
import unreal

root_path = {json.dumps(path)}
name_filter = {json.dumps(str(name_contains).lower())}
class_filter = {json.dumps(str(class_filter).lower())}
max_results = {max_results}

registry = unreal.AssetRegistryHelpers.get_asset_registry()
asset_paths = unreal.EditorAssetLibrary.list_assets(root_path, recursive=True, include_folder=False)
items = []
for obj_path in asset_paths:
    pkg_path = obj_path.split('.')[0]
    if name_filter and name_filter not in pkg_path.lower():
        continue
    asset_data = registry.get_asset_by_object_path(obj_path)
    cls_name = str(asset_data.asset_class_path.asset_name) if asset_data and asset_data.is_valid() else ""
    if class_filter and class_filter not in cls_name.lower():
        continue
    items.append({{"asset_path": pkg_path, "object_path": obj_path, "class": cls_name}})
    if max_results > 0 and len(items) >= max_results:
        break

print({json.dumps(RESULT_MARKER)} + json.dumps({{"count": len(items), "assets": items}}, ensure_ascii=False))
"""
    return _extract_marked_json(_bridge.run_python(remote_code, exec_mode="ExecuteFile"))


def _handle_ue_get_asset_info(args: dict[str, Any]) -> Any:
    asset_path = str(args["asset_path"])
    remote_code = f"""
import json
import unreal

asset_path = {json.dumps(asset_path)}
asset = unreal.EditorAssetLibrary.load_asset(asset_path)
if asset is None:
    payload = {{"found": False, "asset_path": asset_path}}
else:
    info = {{
        "found": True,
        "asset_path": asset_path,
        "name": asset.get_name(),
        "class": asset.get_class().get_name(),
    }}
    if isinstance(asset, unreal.AnimSequenceBase):
        skel = asset.get_skeleton()
        info["skeleton"] = skel.get_path_name() if skel else None
        try:
            info["sequence_length"] = float(asset.get_play_length())
        except Exception:
            pass
        try:
            info["rate_scale"] = float(asset.get_editor_property("rate_scale"))
        except Exception:
            pass
    if isinstance(asset, unreal.AnimSequence):
        for prop in ("enable_root_motion", "force_root_lock", "root_motion_root_lock"):
            try:
                val = asset.get_editor_property(prop)
                info[prop] = str(val) if not isinstance(val, (bool, int, float)) else val
            except Exception:
                pass
        try:
            curve_names = unreal.AnimationLibrary.get_animation_curve_names(asset, unreal.RawCurveTrackTypes.RCT_FLOAT)
            info["float_curves"] = [str(c) for c in curve_names]
        except Exception:
            pass
    if isinstance(asset, unreal.SkeletalMesh):
        try:
            skel = asset.get_editor_property("skeleton")
            info["skeleton"] = skel.get_path_name() if skel else None
        except Exception:
            pass
        try:
            sockets = []
            for idx in range(asset.num_sockets()):
                sock = asset.get_socket_by_index(idx)
                if sock:
                    sockets.append({{
                        "socket_name": str(sock.socket_name),
                        "bone_name": str(sock.bone_name),
                        "relative_location": [sock.relative_location.x, sock.relative_location.y, sock.relative_location.z],
                        "relative_rotation": [sock.relative_rotation.pitch, sock.relative_rotation.yaw, sock.relative_rotation.roll],
                    }})
            info["sockets"] = sockets
        except Exception:
            pass
    payload = info

print({json.dumps(RESULT_MARKER)} + json.dumps(payload, ensure_ascii=False))
"""
    return _extract_marked_json(_bridge.run_python(remote_code, exec_mode="ExecuteFile"))


def _handle_ue_list_level_actors(args: dict[str, Any]) -> Any:
    class_filter = args.get("class_filter") or ""
    label_contains = args.get("label_contains") or ""
    remote_code = f"""
import json
import unreal

class_filter = {json.dumps(str(class_filter).lower())}
label_filter = {json.dumps(str(label_contains).lower())}

subsys = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
actors = subsys.get_all_level_actors()
items = []
for actor in actors:
    if actor is None:
        continue
    cls_name = actor.get_class().get_name()
    label = actor.get_actor_label()
    if class_filter and class_filter not in cls_name.lower():
        continue
    if label_filter and label_filter not in label.lower():
        continue
    loc = actor.get_actor_location()
    rot = actor.get_actor_rotation()
    items.append({{
        "label": label,
        "name": actor.get_name(),
        "class": cls_name,
        "location": [round(loc.x, 3), round(loc.y, 3), round(loc.z, 3)],
        "rotation": [round(rot.pitch, 3), round(rot.yaw, 3), round(rot.roll, 3)],
    }})

print({json.dumps(RESULT_MARKER)} + json.dumps({{"count": len(items), "actors": items}}, ensure_ascii=False))
"""
    return _extract_marked_json(_bridge.run_python(remote_code, exec_mode="ExecuteFile"))


TOOL_HANDLERS = {
    "ue_ping": _handle_ue_ping,
    "ue_execute_python": _handle_ue_execute_python,
    "ue_list_assets": _handle_ue_list_assets,
    "ue_get_asset_info": _handle_ue_get_asset_info,
    "ue_list_level_actors": _handle_ue_list_level_actors,
}


def _write_message(payload: dict[str, Any]) -> None:
    line = json.dumps(payload, ensure_ascii=False, separators=(",", ":"))
    sys.stdout.write(line + "\n")
    sys.stdout.flush()


def _send_result(req_id: Any, result: Any) -> None:
    _write_message({"jsonrpc": "2.0", "id": req_id, "result": result})


def _send_error(req_id: Any, code: int, message: str) -> None:
    _write_message({"jsonrpc": "2.0", "id": req_id, "error": {"code": code, "message": message}})


def _handle_request(msg: dict[str, Any]) -> None:
    req_id = msg.get("id")
    method = msg.get("method")
    params = msg.get("params") or {}

    # Notifications have no id and must not receive a response.
    if req_id is None:
        return

    if method == "initialize":
        client_version = params.get("protocolVersion") or "2024-11-05"
        _send_result(
            req_id,
            {
                "protocolVersion": client_version,
                "capabilities": {"tools": {}},
                "serverInfo": {"name": "unreal-editor", "version": "1.0.0"},
            },
        )
        return

    if method == "ping":
        _send_result(req_id, {})
        return

    if method == "tools/list":
        _send_result(req_id, {"tools": TOOLS_SPEC})
        return

    if method == "tools/call":
        tool_name = params.get("name")
        arguments = params.get("arguments") or {}
        handler = TOOL_HANDLERS.get(tool_name)
        if handler is None:
            _send_result(
                req_id,
                {
                    "content": [{"type": "text", "text": f"Unknown tool: {tool_name}"}],
                    "isError": True,
                },
            )
            return
        try:
            tool_result = handler(arguments)
            text = json.dumps(tool_result, ensure_ascii=False, indent=2)
            _send_result(
                req_id,
                {
                    "content": [{"type": "text", "text": text}],
                    "isError": False,
                },
            )
        except Exception as exc:
            _send_result(
                req_id,
                {
                    "content": [{"type": "text", "text": f"Error: {exc}"}],
                    "isError": True,
                },
            )
        return

    _send_error(req_id, -32601, f"Method not found: {method}")


def main() -> int:
    try:
        for raw_line in sys.stdin:
            line = raw_line.strip()
            if not line:
                continue
            try:
                msg = json.loads(line)
            except json.JSONDecodeError as exc:
                logger.warning("Invalid JSON line: %s", exc)
                continue
            if isinstance(msg, dict):
                _handle_request(msg)
    finally:
        _bridge.reset()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
