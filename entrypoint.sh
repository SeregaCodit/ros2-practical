#!/bin/bash
set -e

# Source ROS 2 base underlay
source "/opt/ros/${ROS_DISTRO}/setup.bash"

# Source third-party camera underlay
source /opt/camera_ws/install/local_setup.bash

# Source colcon autocomplete, if available
COLCON_HOOK="/usr/share/colcon_argcomplete/hook/colcon-argcomplete.bash"

if [ -f "$COLCON_HOOK" ]; then
    source "$COLCON_HOOK"
fi

# Source application workspace, if built
if [ -f /ros2-ws/install/local_setup.bash ]; then
    source /ros2-ws/install/local_setup.bash
fi

exec "$@"
