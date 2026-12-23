#!/usr/bin/env python3

import argparse
import csv
import math
import os
import shutil
import signal
import subprocess
import sys
import time

from dataclasses import dataclass
from datetime import datetime
from pathlib import Path

import psutil
import yaml

import rclpy

from ament_index_python.packages import (
    get_package_share_directory,
)

from rclpy.node import Node
from rclpy.qos import qos_profile_sensor_data
from rclpy.signals import SignalHandlerOptions

from std_msgs.msg import Bool
from sensor_msgs.msg import CompressedImage
from vision_msgs.msg import Detection2DArray
from system_interfaces.msg import (
    AggregatedLifecycleState,
)
from rclpy.parameter_client import (
    AsyncParameterClient,
)


ROBOT_NS = "/robot_01"

CV_NS = f"{ROBOT_NS}/subsystem/cv"

DETECTOR_TOPIC = (
    f"{CV_NS}/object_detector/result"
)

VISUALISER_TOPIC = (
    f"{CV_NS}/visualiser/processed_image"
)

TRIGGER_TOPIC = (
    f"{ROBOT_NS}/subsystem/cv_system/trigger"
)

BUTTON_TOPIC = (
    f"{ROBOT_NS}/interfaces/adapters/button/long_press"
)

CONTAINER_TIMEOUT = (
    "Operation timeout; awaiting late response"
)

MANAGER_KEY = "/**/subsystem/cv/cv_system_manager"

DETECTOR_KEY = "/**/object_detector"


@dataclass(frozen=True)
class TestCase:

    manager: str
    ncnn_threads: int
    inference_workers: int
    ipc: bool
    repetition: int

    def name(self):

        return (
            f"{self.manager}"
            f"_n{self.ncnn_threads}"
            f"_w{self.inference_workers}"
            f"_ipc{int(self.ipc)}"
            f"_r{self.repetition}"
        )


class BenchmarkError(RuntimeError):
    pass


class ContainerTimeout(BenchmarkError):
    pass


class ShutdownError(RuntimeError):
    pass

# # # # # # # # # #
# YAML
# # # # # # # # # #

def load_yaml(path):

    with Path(path).open(
        "r",
        encoding="utf-8",
    ) as file:
        return yaml.safe_load(file)


def save_yaml(path, data):

    with Path(path).open(
        "w",
        encoding="utf-8",
    ) as file:

        yaml.safe_dump(
            data,
            file,
            sort_keys=False,
            allow_unicode=True,
        )


def package_config(package, filename):

    return (
        Path(get_package_share_directory(package))
        / "config"
        / filename
    )


def load_config(path):

    cfg = load_yaml(path)["benchmark"]

    managers = cfg["managers"]

    if (
        not isinstance(managers, list)
        or not managers
        or not all(
            name in ("process", "container", "lifecycle")
            for name in managers
        )
    ):
        raise ValueError("Invalid managers configuration")

    if len(managers) != len(set(managers)):
        raise ValueError("Duplicate managers")

    for name in (
        "ncnn_threads",
        "inference_workers",
    ):
        limits = cfg[name]

        minimum = limits["min"]
        maximum = limits["max"]

        if (
            type(minimum) is not int
            or type(maximum) is not int
            or not 1 <= minimum <= maximum <= 4
        ):
            raise ValueError(
                f"Invalid range for {name}"
            )

    ipc = cfg["intra_process_comms"]

    if isinstance(ipc, bool):
        ipc = [ipc]

    if (
        not isinstance(ipc, list)
        or not ipc
        or not all(type(v) is bool for v in ipc)
    ):
        raise ValueError(
            "Invalid intra_process_comms"
        )

    cfg["intra_process_comms"] = list(
        dict.fromkeys(ipc)
    )

    for section, key in (
        (cfg, "repetitions"),
        (cfg["retry"], "max_attempts"),
    ):
        if (
            type(section[key]) is not int
            or section[key] < 1
        ):
            raise ValueError(
                f"Invalid {key}"
            )

    for section, names in (
        (
            "timing",
            [
                "initial_warmup_sec",
                "warmup_sec",
                "test_duration_sec",
                "cooldown_sec",
            ],
        ),
        (
            "timeouts",
            [
                "startup_sec",
                "activation_sec",
                "stream_stall_sec",
                "shutdown_sec",
            ],
        ),
        ("retry", ["delay_sec"]),
    ):
        for key in names:

            value = cfg[section][key]

            if (
                type(value) not in (int, float)
                or not math.isfinite(value)
                or value < 0
            ):
                raise ValueError(
                    f"Invalid {section}.{key}"
                )

            if (
                section == "timeouts"
                or key == "test_duration_sec"
            ) and value == 0:
                raise ValueError(
                    f"{key} must be positive"
                )

    return cfg

# # # # # # # # # # # # # # # # # # # #
# TEST MATRIX GENERATION
# # # # # # # # # # # # # # # # # # # #

def generate_cases(cfg):

    ncnn = cfg["ncnn_threads"]

    workers = cfg["inference_workers"]

    cases = []

    for manager in cfg["managers"]:

        ipc_modes = (
            [False]
            if manager == "process"
            else cfg["intra_process_comms"]
        )

        for ipc in ipc_modes:

            for n in range(
                ncnn["min"],
                ncnn["max"] + 1,
            ):

                for w in range(
                    workers["min"],
                    workers["max"] + 1,
                ):

                    for repetition in range(
                        1,
                        cfg["repetitions"] + 1,
                    ):

                        cases.append(
                            TestCase(
                                manager=manager,
                                ncnn_threads=n,
                                inference_workers=w,
                                ipc=ipc,
                                repetition=repetition,
                            )
                        )

    return cases

# # # # # # # # # # # # # # # # # # # #
# SESSION CONFIG GENERATION
# # # # # # # # # # # # # # # # # # # #
def verify_detector_parameters(
    monitor,
    session,
    case,
):

    client = AsyncParameterClient(
        monitor,
        f"{CV_NS}/object_detector",
    )

    spin_until(
        monitor,
        session,
        client.services_are_ready,
        5.0,
        "Detector parameter services unavailable",
    )

    future = client.get_parameters([
        "num_threads",
        "inference_workers",
    ])

    spin_until(
        monitor,
        session,
        future.done,
        5.0,
        "Detector parameter request timeout",
    )

    response = future.result()

    if response is None or len(response.values) != 2:

        raise BenchmarkError(
            "Invalid detector parameter response"
        )

    actual_threads = (
        response.values[0].integer_value
    )

    actual_workers = (
        response.values[1].integer_value
    )

    if (
        actual_threads != case.ncnn_threads
        or actual_workers != case.inference_workers
    ):

        raise BenchmarkError(
            "Detector configuration mismatch. "
            f"Expected NCNN={case.ncnn_threads}, "
            f"workers={case.inference_workers}. "
            f"Actual NCNN={actual_threads}, "
            f"workers={actual_workers}"
        )

    print(
        f"[INFO] Verified NCNN={actual_threads}, "
        f"workers={actual_workers}",
        flush=True,
    )

def prepare_command(case, session_dir):

    detector_source = package_config(
        "object_detector",
        "object_detector.yaml",
    )

    detector_config = load_yaml(
        detector_source
    )

    detector_params = detector_config[
        DETECTOR_KEY
    ]["ros__parameters"]

    detector_params["num_threads"] = (
        case.ncnn_threads
    )

    detector_params["inference_workers"] = (
        case.inference_workers
    )

    detector_file = (
        session_dir / "object_detector.yaml"
    )

    save_yaml(
        detector_file,
        detector_config,
    )

    command = [
        "ros2",
        "launch",
        "robot_bringup",
        "robot.launch.py",
        f"cv_manager_type:={case.manager}",
    ]

    if case.manager == "process":

        source = package_config(
            "robot_bringup",
            "subsystems.yaml",
        )

        config = load_yaml(source)

        manager_params = config[
            MANAGER_KEY
        ]["ros__parameters"]

        original_command = (
            manager_params["command"]
        )

        original_command = [
            argument
            for argument in original_command
            if not argument.startswith(
                "object_detector_params:="
            )
        ]

        original_command.append(
            f"object_detector_params:={detector_file}"
        )

        manager_params["command"] = (
            original_command
        )

        process_file = (
            session_dir / "subsystems.yaml"
        )

        save_yaml(process_file, config)

        command.append(
            f"subsystems_params:={process_file}"
        )

    elif case.manager == "container":

        source = package_config(
            "robot_bringup",
            "cv_components.manifest.yaml",
        )

        manifest = load_yaml(source)

        detector_found = False

        for component in manifest["components"]:

            component[
                "use_intra_process_comms"
            ] = case.ipc

            if (
                component["node_name"]
                == "object_detector"
            ):
                detector_found = True

                component.pop(
                    "params_package",
                    None,
                )

                component["params_file"] = str(
                    detector_file
                )

        if not detector_found:
            raise BenchmarkError(
                "Detector missing in manifest"
            )

        manifest_file = (
            session_dir
            / "cv_components.manifest.yaml"
        )

        save_yaml(
            manifest_file,
            manifest,
        )

        command.append(
            f"cv_manifest:={manifest_file}"
        )

    elif case.manager == "lifecycle":

        command.extend([
            f"cv_detector_params:={detector_file}",
            (
                "cv_intra_process_comms:="
                f"{str(case.ipc).lower()}"
            ),
        ])

    return command

# # # # # # # # # # # # # # # # # # # #
# MEASUREMENTS
# # # # # # # # # # # # # # # # # # # #

# CPU TEMP
def read_temperature():

    path = Path(
        "/sys/class/thermal/thermal_zone0/temp"
    )

    try:
        return round(
            int(path.read_text().strip()) / 1000,
            2,
        )

    except (OSError, ValueError):
        return None

# CPU FREQ
def read_cpu_frequency():

    path = Path(
        "/sys/devices/system/cpu/cpu0/"
        "cpufreq/scaling_cur_freq"
    )

    try:

        return round(
            int(path.read_text().strip()) / 1000,
            2,
        )

    except (OSError, ValueError):

        return None
    
# TOTAL PSS
def read_total_pss():

    total_kib = 0

    readable = 0

    for path in Path("/proc").glob(
        "[0-9]*/smaps_rollup"
    ):

        try:
            with path.open() as file:

                for line in file:

                    if line.startswith("Pss:"):

                        total_kib += int(
                            line.split()[1]
                        )

                        readable += 1

                        break

        except (
            OSError,
            ValueError,
            IndexError,
        ):
            continue

    if readable == 0:
        return None

    return round(total_kib / 1024, 2)

# P50 AND P95
def percentile(values, percent):

    if not values:
        return None

    ordered = sorted(values)

    position = (
        (len(ordered) - 1)
        * percent
        / 100.0
    )

    lower = math.floor(position)
    upper = math.ceil(position)

    fraction = position - lower

    value = (
        ordered[lower] * (1 - fraction)
        + ordered[upper] * fraction
    )

    return round(value, 3)

# # # # # # # # # # # # # # # # # # # #
# COLLECT METRICS
# # # # # # # # # # # # # # # # # # # #

class StreamMetrics:

    def __init__(self):

        self.first_message = None
        self.last_message = None

        self.frames = 0

        self.invalid_timestamps = 0

        self.latencies = []

    def reset_measurement(self):

        self.frames = 0

        self.invalid_timestamps = 0

        self.latencies.clear()

    def receive(
        self,
        message,
        now_ns,
        measuring,
    ):

        current = time.monotonic()

        if self.first_message is None:
            self.first_message = current

        self.last_message = current

        if not measuring:
            return

        self.frames += 1

        stamp = message.header.stamp

        stamp_ns = (
            stamp.sec * 1_000_000_000
            + stamp.nanosec
        )

        if stamp_ns <= 0 or stamp_ns > now_ns:

            self.invalid_timestamps += 1

            return

        latency_ms = (
            now_ns - stamp_ns
        ) / 1_000_000

        self.latencies.append(
            latency_ms
        )

    def report(self, prefix, duration):

        return {
            f"{prefix}_frames":
                self.frames,

            f"{prefix}_fps":
                round(
                    self.frames / duration,
                    3,
                ),

            f"{prefix}_p50_ms":
                percentile(
                    self.latencies,
                    50,
                ),

            f"{prefix}_p95_ms":
                percentile(
                    self.latencies,
                    95,
                ),

            f"{prefix}_invalid_stamps":
                self.invalid_timestamps,
        }

class BenchmarkMonitor(Node):

    def __init__(self, manager):

        super().__init__(
            f"cv_benchmark_{os.getpid()}"
        )
        self.manager = manager

        self.lifecycle_ready = False
        self.detector = StreamMetrics()
        self.first_active_trigger = None
        self.visualiser = StreamMetrics()

        self.measuring = False

        self.trigger = None

        self.last_trigger = None

        self.control_lost = False

        self.active_phase = False

        self.detector_sub = (
            self.create_subscription(
                Detection2DArray,
                DETECTOR_TOPIC,
                self.on_detector,
                qos_profile_sensor_data,
            )
        )

        self.visualiser_sub = (
            self.create_subscription(
                CompressedImage,
                VISUALISER_TOPIC,
                self.on_visualiser,
                qos_profile_sensor_data,
            )
        )

        self.trigger_sub = (
            self.create_subscription(
                Bool,
                TRIGGER_TOPIC,
                self.on_trigger,
                1,
            )
        )

        if self.manager == "lifecycle":

            self.manager_state_sub = (
                self.create_subscription(
                    AggregatedLifecycleState,
                    f"{ROBOT_NS}/subsystem/cv_system/state",
                    self.on_manager_state,
                    1,
                )
            )

    def on_manager_state(self, msg):

        from lifecycle_msgs.msg import State

        expected_nodes = {
            f"{CV_NS}/visualiser",
            f"{CV_NS}/object_detector",
        }

        actual_nodes = {
            node.node_name
            for node in msg.nodes
        }

        self.lifecycle_ready = (
            msg.manager_state
            == AggregatedLifecycleState.INACTIVE

            and actual_nodes == expected_nodes

            and all(
                node.reachable
                and node.state.id
                == State.PRIMARY_STATE_INACTIVE
                for node in msg.nodes
            )
        )

    def on_detector(self, msg):

        self.detector.receive(
            msg,
            self.get_clock().now().nanoseconds,
            self.measuring,
        )

    def on_visualiser(self, msg):

        self.visualiser.receive(
            msg,
            self.get_clock().now().nanoseconds,
            self.measuring,
        )

    def on_trigger(self, msg):

        current = time.monotonic()

        if (
            msg.data
            and self.first_active_trigger is None
        ):
            self.first_active_trigger = current

        self.trigger = msg.data

        self.last_trigger = current

        if self.active_phase and not msg.data:
            self.control_lost = True


    def ready(self):

        if self.trigger is not False:
            return False

        if self.last_trigger is None:
            return False

        if (
            time.monotonic()
            - self.last_trigger
            > 1.0
        ):
            return False

        if (
            self.manager == "lifecycle"
            and not self.lifecycle_ready
        ):
            return False

        return self.count_subscribers(
            BUTTON_TOPIC
        ) > 0

    def pipeline_active(self):

        return (
            self.trigger is True
            and self.detector.first_message
            is not None
            and self.visualiser.first_message
            is not None
        )

    def check_streams(self, stall_timeout):

        now = time.monotonic()

        if self.control_lost:
            raise BenchmarkError(
                "Unexpected DISARM"
            )

        if (
            self.last_trigger is None
            or now - self.last_trigger > 2.0
        ):
            raise BenchmarkError(
                "Control heartbeat lost"
            )

        for name, stream in (
            ("detector", self.detector),
            ("visualiser", self.visualiser),
        ):

            if (
                stream.last_message is None
                or now - stream.last_message
                > stall_timeout
            ):
                raise BenchmarkError(
                    f"{name} stream stalled"
                )

    def begin_measurement(self):

        self.detector.reset_measurement()

        self.visualiser.reset_measurement()

        self.measuring = True

    def end_measurement(self):

        self.measuring = False


class RobotSession:

    def __init__(self, command, directory):

        self.command = command

        self.directory = directory

        self.process = None

        self.session_id = None

        self.log_writer = None
        self.log_reader = None

        self.log_tail = ""

        self.timeout_detected = False

    def start(self):

        log_path = (
            self.directory / "launch.log"
        )

        self.log_writer = log_path.open(
            "wb",
            buffering=0,
        )

        env = os.environ.copy()

        env["RCUTILS_COLORIZED_OUTPUT"] = "0"

        env["PYTHONUNBUFFERED"] = "1"

        self.process = subprocess.Popen(
            self.command,
            stdout=self.log_writer,
            stderr=subprocess.STDOUT,
            env=env,
            start_new_session=True,
        )

        self.session_id = self.process.pid

        self.log_reader = log_path.open(
            "r",
            encoding="utf-8",
            errors="replace",
        )

    def scan_logs(self):

        if self.log_reader is None:
            return

        chunk = self.log_reader.read()

        if not chunk:
            return

        text = self.log_tail + chunk

        if CONTAINER_TIMEOUT in text:
            self.timeout_detected = True

        self.log_tail = text[-256:]

    def check(self):

        self.scan_logs()

        if self.timeout_detected:
            raise ContainerTimeout(
                CONTAINER_TIMEOUT
            )

        if self.process.poll() is not None:
            raise BenchmarkError(
                "robot_bringup exited unexpectedly "
                f"with code {self.process.returncode}"
            )

    def members(self):

        if self.session_id is None:
            return []

        # Reap the launch process when it exits.
        self.process.poll()

        result = []

        for proc in psutil.process_iter():

            try:
                if (
                    os.getsid(proc.pid)
                    != self.session_id
                ):
                    continue

                if (
                    proc.status()
                    == psutil.STATUS_ZOMBIE
                ):
                    continue

                result.append(proc)

            except (
                ProcessLookupError,
                PermissionError,
                psutil.NoSuchProcess,
                psutil.AccessDenied,
            ):
                continue

        return result

    def wait_empty(self, timeout):

        deadline = time.monotonic() + timeout

        while time.monotonic() < deadline:

            self.scan_logs()

            if not self.members():
                return True

            time.sleep(0.2)

        return not self.members()

    def signal_members(self, sig):

        for proc in self.members():

            try:
                proc.send_signal(sig)

            except (
                psutil.NoSuchProcess,
                psutil.AccessDenied,
            ):
                continue

    def shutdown(self, timeout):

        started = time.monotonic()

        try:
            if self.process is None:
                return 0.0

            if self.process.poll() is None:

                try:
                    self.process.send_signal(
                        signal.SIGINT
                    )

                except ProcessLookupError:
                    pass

            if not self.wait_empty(timeout):

                print(
                    "[WARN] Escalating to SIGTERM",
                    flush=True,
                )

                self.signal_members(
                    signal.SIGTERM
                )

                if not self.wait_empty(5.0):

                    print(
                        "[WARN] Escalating to SIGKILL",
                        flush=True,
                    )

                    self.signal_members(
                        signal.SIGKILL
                    )

                    if not self.wait_empty(5.0):

                        raise ShutdownError(
                            "Robot session still has "
                            "running processes"
                        )

            self.process.wait(timeout=2)

            self.scan_logs()

            return round(
                time.monotonic() - started,
                3,
            )

        finally:

            if self.log_reader:
                self.log_reader.close()

            if self.log_writer:
                self.log_writer.close()


# ROS EVENTS WAIT
def spin_until(
    monitor,
    session,
    condition,
    timeout,
    error_message,
):

    deadline = time.monotonic() + timeout

    while time.monotonic() < deadline:

        session.check()

        rclpy.spin_once(
            monitor,
            timeout_sec=0.05,
        )

        if condition():
            return

    raise BenchmarkError(
        error_message
    )


def press_button(
    monitor,
    session,
    directory,
    timeout,
):

    command = [
        "ros2",
        "topic",
        "pub",
        "--once",
        BUTTON_TOPIC,
        "std_msgs/msg/Bool",
        "{data: true}",
    ]

    started = time.monotonic()

    with (
        directory / "button.log"
    ).open("ab") as log:

        publisher = subprocess.Popen(
            command,
            stdout=log,
            stderr=subprocess.STDOUT,
            start_new_session=True,
        )

        try:
            spin_until(
                monitor,
                session,
                lambda: publisher.poll()
                is not None,
                timeout,
                "Long press publisher timeout",
            )

            if publisher.returncode != 0:

                raise BenchmarkError(
                    "Long press publisher failed"
                )

        finally:

            if publisher.poll() is None:

                publisher.terminate()

                try:
                    publisher.wait(timeout=2)

                except subprocess.TimeoutExpired:

                    publisher.kill()

                    publisher.wait()

    return started


# WARMAP AND NEASUREMENTS
def run_active_phase(
    monitor,
    session,
    duration,
    stall_timeout,
):

    started = time.monotonic()

    deadline = started + duration

    next_log_check = started

    while time.monotonic() < deadline:

        remaining = (
            deadline - time.monotonic()
        )

        rclpy.spin_once(
            monitor,
            timeout_sec=max(
                0.0,
                min(0.05, remaining),
            ),
        )

        now = time.monotonic()

        if now >= next_log_check:

            session.check()

            monitor.check_streams(
                stall_timeout
            )

            next_log_check = now + 0.2

    session.check()

    monitor.check_streams(stall_timeout)

    return time.monotonic() - started


def measure(
    monitor,
    session,
    cfg,
):

    duration = cfg[
        "timing"
    ]["test_duration_sec"]

    stall_timeout = cfg[
        "timeouts"
    ]["stream_stall_sec"]

    temp_start = read_temperature()
    freq_start = read_cpu_frequency()
    pss_start = read_total_pss()

    # Establish the initial CPU counters.
    psutil.cpu_percent(interval=None)

    monitor.begin_measurement()

    try:
        elapsed = run_active_phase(
            monitor,
            session,
            duration,
            stall_timeout,
        )

    finally:
        monitor.end_measurement()

    cpu_avg = psutil.cpu_percent(
        interval=None
    )

    temp_end = read_temperature()
    freq_end = read_cpu_frequency()
    pss_end = read_total_pss()

    result = {
        "duration_sec": round(elapsed, 3),
        "cpu_avg_pct": cpu_avg,
        "temp_start_c": temp_start,
        "temp_end_c": temp_end,
        "pss_start_mib": pss_start,
        "pss_end_mib": pss_end,
        "cpu_freq_start_mhz": freq_start,
        "cpu_freq_end_mhz": freq_end,
    }

    result.update(
        monitor.detector.report(
            "detector",
            elapsed,
        )
    )

    result.update(
        monitor.visualiser.report(
            "visualiser",
            elapsed,
        )
    )

    for name, stream in (
        ("Detector", monitor.detector),
        ("Visualiser", monitor.visualiser),
    ):

        if stream.frames == 0:

            raise BenchmarkError(
                f"{name}: no frames received"
            )

        if not stream.latencies:

            raise BenchmarkError(
                f"{name}: no valid timestamps"
            )

    return result


def run_session(
    case,
    directory,
    cfg,
    initial_warmup=False,
):

    directory.mkdir(
        parents=True,
        exist_ok=False,
    )

    timing = cfg["timing"]

    timeouts = cfg["timeouts"]

    command = prepare_command(
        case,
        directory,
    )

    session = RobotSession(
        command,
        directory,
    )

    monitor = BenchmarkMonitor(case.manager)

    result = {}

    try:
        print(
            "[INFO] Starting robot_bringup",
            flush=True,
        )

        start_time = time.monotonic()

        session.start()

        spin_until(
            monitor,
            session,
            monitor.ready,
            timeouts["startup_sec"],
            "Robot readiness timeout",
        )

        result["startup_ready_sec"] = round(
            time.monotonic() - start_time,
            3,
        )

        print(
            "[INFO] Publishing long press",
            flush=True,
        )

        activation_start = press_button(
            monitor,
            session,
            directory,
            timeouts["activation_sec"],
        )

        activation_remaining = (
            timeouts["activation_sec"]
            - (
                time.monotonic()
                - activation_start
            )
        )

        spin_until(
            monitor,
            session,
            monitor.pipeline_active,
            max(0.1, activation_remaining),
            "CV activation timeout",
        )

        monitor.active_phase = True

        verify_detector_parameters(
            monitor,
            session,
            case,
        )

        result["first_detection_ms"] = round(
            (
                monitor.detector.first_message
                - activation_start
            ) * 1000,
            3,
        )

        result["first_visualiser_ms"] = round(
            (
                monitor.visualiser.first_message
                - activation_start
            ) * 1000,
            3,
        )

        result["trigger_to_detection_ms"] = round(
            (
                monitor.detector.first_message
                - monitor.first_active_trigger
            ) * 1000,
            3,
        )

        result["trigger_to_visualiser_ms"] = round(
            (
                monitor.visualiser.first_message
                - monitor.first_active_trigger
            ) * 1000,
            3,
        )

        if (
            result["first_detection_ms"] < 0
            or result["first_visualiser_ms"] < 0
        ):
            raise BenchmarkError(
                "CV data received before activation"
            )

        print(
            "[INFO] CV pipeline active",
            flush=True,
        )

        warmup = (
            timing["initial_warmup_sec"]
            if initial_warmup
            else timing["warmup_sec"]
        )

        print(
            f"[INFO] Warmup: {warmup} sec",
            flush=True,
        )

        run_active_phase(
            monitor,
            session,
            warmup,
            timeouts["stream_stall_sec"],
        )

        if not initial_warmup:

            print(
                "[INFO] Measuring: "
                f"{timing['test_duration_sec']} sec",
                flush=True,
            )

            result.update(
                measure(
                    monitor,
                    session,
                    cfg,
                )
            )

    finally:

        monitor.active_phase = False

        print(
            "[INFO] Stopping robot session",
            flush=True,
        )

        try:
            result["shutdown_sec"] = (
                session.shutdown(
                    timeouts["shutdown_sec"]
                )
            )

        finally:
            monitor.destroy_node()

    if session.timeout_detected:

        raise ContainerTimeout(
            CONTAINER_TIMEOUT
        )

    return result

# # # # # # # # # # # # # # #
# REPORTS
# # # # # # # # # # # # # # #
CSV_COLUMNS = [
    "timestamp",
    "test_id",
    "manager",
    "ncnn_threads",
    "inference_workers",
    "ipc",
    "repetition",
    "attempt",
    "cpu_freq_start_mhz",
    "cpu_freq_end_mhz",

    "warmup_sec",
    "duration_sec",

    "detector_frames",
    "detector_fps",
    "detector_p50_ms",
    "detector_p95_ms",
    "detector_invalid_stamps",

    "visualiser_frames",
    "visualiser_fps",
    "visualiser_p50_ms",
    "visualiser_p95_ms",
    "visualiser_invalid_stamps",

    "cpu_avg_pct",
    "temp_start_c",
    "temp_end_c",

    "pss_start_mib",
    "pss_end_mib",

    "startup_ready_sec",
    "trigger_to_detection_ms",
    "first_detection_ms",
    "trigger_to_visualiser_ms",
    "first_visualiser_ms",
    "shutdown_sec",

    "status",
    "error",
    "session_dir",
]

def print_report(row):

    print()
    print("=" * 64)

    print(
        f"Result: {row['status']}"
    )

    print(
        f"Manager: {row['manager']} | "
        f"NCNN: {row['ncnn_threads']} | "
        f"Workers: {row['inference_workers']} | "
        f"IPC: {row['ipc']}"
    )

    print("-" * 64)

    if row["status"] != "OK":

        print(
            f"Error: {row['error']}"
        )

    else:

        for prefix, title in (
            ("detector", "ObjectDetector"),
            ("visualiser", "Visualiser"),
        ):

            print(
                f"{title}:"
            )

            print(
                f"  FPS:       "
                f"{row[prefix + '_fps']}"
            )

            print(
                f"  Frames:    "
                f"{row[prefix + '_frames']}"
            )

            print(
                f"  P50:       "
                f"{row[prefix + '_p50_ms']} ms"
            )

            print(
                f"  P95:       "
                f"{row[prefix + '_p95_ms']} ms"
            )

            print(
                f"  Bad stamps:"
                f" {row[prefix + '_invalid_stamps']}"
            )

        print("-" * 64)

        print(
            f"Average CPU:       "
            f"{row['cpu_avg_pct']} %"
        )

        print(
            f"Temperature:       "
            f"{row['temp_start_c']} -> "
            f"{row['temp_end_c']} C"
        )

        print(
            f"Total PSS:         "
            f"{row['pss_start_mib']} -> "
            f"{row['pss_end_mib']} MiB"
        )

        print(
            f"First detection:   "
            f"{row['first_detection_ms']} ms"
        )

        print(
            f"First image:       "
            f"{row['first_visualiser_ms']} ms"
        )

        print(
            f"Shutdown:          "
            f"{row['shutdown_sec']} sec"
        )

    print(
        f"Session: {row['session_dir']}"
    )

    print("=" * 64, flush=True)


# # # # # # # # # # # # # # #
# EXECUTE
# # # # # # # # # # # # # # #

# WARMAP
def initial_warmup(
    case,
    sessions_dir,
    cfg,
):

    duration = cfg[
        "timing"
    ]["initial_warmup_sec"]

    if duration == 0:
        return

    max_attempts = cfg[
        "retry"
    ]["max_attempts"]

    print()
    print("=" * 64)
    print("INITIAL CPU WARMUP")
    print("=" * 64)

    for attempt in range(
        1,
        max_attempts + 1,
    ):

        directory = (
            sessions_dir
            / f"warmup_attempt_{attempt:02d}"
        )

        try:

            run_session(
                case,
                directory,
                cfg,
                initial_warmup=True,
            )

            print(
                "[INFO] Initial warmup completed",
                flush=True,
            )

            return

        except BenchmarkError as ex:

            print(
                f"[ERROR] Warmup failed: {ex}",
                flush=True,
            )

            if attempt == max_attempts:
                raise

            time.sleep(
                cfg["retry"]["delay_sec"]
            )


# MAIN BANCHMARK CYKLE

def run_benchmark(
    cfg,
    cases,
    output_dir,
):

    sessions_dir = output_dir / "sessions"

    sessions_dir.mkdir()

    csv_path = output_dir / "results.csv"

    max_attempts = cfg[
        "retry"
    ]["max_attempts"]

    retry_delay = cfg[
        "retry"
    ]["delay_sec"]

    cooldown = cfg[
        "timing"
    ]["cooldown_sec"]

    passed = 0

    failed = 0

    retries = 0

    initial_warmup(
        cases[0],
        sessions_dir,
        cfg,
    )

    matrix_started = time.monotonic()

    with csv_path.open(
        "w",
        newline="",
        encoding="utf-8",
    ) as csv_file:

        writer = csv.DictWriter(
            csv_file,
            fieldnames=CSV_COLUMNS,
        )

        writer.writeheader()

        csv_file.flush()

        for test_id, case in enumerate(
            cases,
            start=1,
        ):

            for attempt in range(
                1,
                max_attempts + 1,
            ):

                session_name = (
                    f"{test_id:04d}_"
                    f"{case.name()}_"
                    f"a{attempt}"
                )

                directory = (
                    sessions_dir / session_name
                )

                print()
                print("=" * 64)

                print(
                    f"[{test_id:03d}/{len(cases):03d}] "
                    f"{case.manager} | "
                    f"NCNN={case.ncnn_threads} | "
                    f"Workers={case.inference_workers} | "
                    f"IPC={case.ipc} | "
                    f"Repeat={case.repetition}"
                )

                print(
                    f"Attempt {attempt}/{max_attempts}"
                )

                print("=" * 64, flush=True)

                row = {
                    "timestamp":
                        datetime.now().astimezone()
                        .isoformat(timespec="seconds"),

                    "test_id": test_id,

                    "manager": case.manager,

                    "ncnn_threads":
                        case.ncnn_threads,

                    "inference_workers":
                        case.inference_workers,

                    "ipc": case.ipc,

                    "repetition":
                        case.repetition,

                    "attempt": attempt,

                    "warmup_sec":
                        cfg["timing"]["warmup_sec"],

                    "status": "OK",

                    "error": "",

                    "session_dir":
                        str(directory),
                }

                fatal = None

                try:

                    result = run_session(
                        case,
                        directory,
                        cfg,
                    )

                    row.update(result)

                except BenchmarkError as ex:

                    row["error"] = str(ex)

                    if attempt < max_attempts:

                        row["status"] = "RETRY"

                        retries += 1

                    else:

                        row["status"] = "FAILED"

                except ShutdownError as ex:

                    row["status"] = "FAILED"

                    row["error"] = str(ex)

                    fatal = ex

                writer.writerow(row)

                csv_file.flush()

                os.fsync(csv_file.fileno())

                print_report(row)

                if fatal is not None:
                    raise fatal

                if row["status"] == "OK":

                    passed += 1

                    break

                if row["status"] == "FAILED":

                    failed += 1

                    break

                print(
                    "[INFO] Retrying the same "
                    f"configuration in {retry_delay} sec",
                    flush=True,
                )

                time.sleep(retry_delay)

            elapsed = (
                time.monotonic()
                - matrix_started
            )

            average = elapsed / test_id

            remaining = (
                len(cases) - test_id
            ) * average

            print(
                f"[PROGRESS] "
                f"{test_id}/{len(cases)} | "
                f"OK={passed} | "
                f"FAILED={failed} | "
                f"RETRIES={retries} | "
                f"ETA={remaining / 60:.1f} min",
                flush=True,
            )

            if test_id < len(cases):

                print(
                    f"[INFO] Cooldown: {cooldown} sec",
                    flush=True,
                )

                time.sleep(cooldown)

    print()
    print("=" * 64)
    print("BENCHMARK COMPLETED")
    print("=" * 64)

    print(f"Passed:      {passed}")
    print(f"Failed:      {failed}")
    print(f"Retries:     {retries}")
    print(f"Results:     {csv_path}")

    return 0 if failed == 0 else 1


def main():

    parser = argparse.ArgumentParser(
        description=(
            "ROS 2 Practical automated CV benchmark"
        )
    )

    parser.add_argument(
        "--config",
        type=Path,
        default=Path(__file__).with_name(
            "benchmark.yaml"
        ),
    )

    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Print test matrix without launching ROS",
    )

    args = parser.parse_args()

    cfg = load_config(args.config)

    cases = generate_cases(cfg)

    timing = cfg["timing"]

    estimated_seconds = (
        timing["initial_warmup_sec"]
        + len(cases) * (
            timing["warmup_sec"]
            + timing["test_duration_sec"]
        )
        + max(0, len(cases) - 1)
        * timing["cooldown_sec"]
    )

    print("=" * 64)

    print("ROS 2 PRACTICAL — CV BENCHMARK")

    print("=" * 64)

    print(f"Managers: {cfg['managers']}")

    print(
        f"NCNN threads: "
        f"{cfg['ncnn_threads']}"
    )

    print(
        f"Inference workers: "
        f"{cfg['inference_workers']}"
    )

    print(
        f"IPC: {cfg['intra_process_comms']}"
    )

    print(
        f"Repetitions: {cfg['repetitions']}"
    )

    print(f"Total tests: {len(cases)}")

    print(
        f"Minimum duration: "
        f"{estimated_seconds / 3600:.2f} hours"
    )

    if args.dry_run:

        for index, case in enumerate(
            cases,
            start=1,
        ):
            print(
                f"{index:04d} | {case.name()}"
            )

        return 0

    output_dir = (
        Path(cfg["output"]["directory"])
        .expanduser()
        .resolve()
        / datetime.now().strftime(
            "%Y%m%d_%H%M%S"
        )
    )

    output_dir.mkdir(
        parents=True,
        exist_ok=False,
    )

    shutil.copy2(
        args.config,
        output_dir / "benchmark.yaml",
    )

    print(f"Output: {output_dir}", flush=True)

    def stop_handler(signum, frame):
        raise KeyboardInterrupt

    signal.signal(
        signal.SIGTERM,
        stop_handler,
    )

    rclpy.init(
        args=[],
        signal_handler_options=(
            SignalHandlerOptions.NO
        ),
    )

    try:

        return run_benchmark(
            cfg,
            cases,
            output_dir,
        )

    except KeyboardInterrupt:

        print(
            "\n[INFO] Benchmark interrupted",
            flush=True,
        )

        return 130

    except (BenchmarkError, ShutdownError) as ex:

        print(
            f"[FATAL] {ex}",
            file=sys.stderr,
            flush=True,
        )

        return 1

    finally:

        if rclpy.ok():
            rclpy.shutdown()


if __name__ == "__main__":
    sys.exit(main())