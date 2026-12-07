ARG ROS_DISTRO=lyrical

FROM ros:${ROS_DISTRO}-ros-base-resolute

ARG ROS_DISTRO
ARG CAMERA_ROS_VERSION=0.7.0
ARG NCNN_VERSION=20261020
ARG NCNN_BUILD_JOBS=2

ARG USERNAME=ros
ARG USER_UID=1000
ARG USER_GID=1000

ENV DEBIAN_FRONTEND=noninteractive
ENV LANG=en_US.UTF-8
ENV LC_ALL=en_US.UTF-8
ENV ROS_DISTRO=${ROS_DISTRO}
ENV SHELL=/bin/bash

# Development tooling
# Generate compilation database for IDE integration
ENV CMAKE_EXPORT_COMPILE_COMMANDS=ON


# Create a non-root user or rename default existing
RUN apt-get update && apt-get install -y \
    sudo \
    locales \
    nano \
    #dev tools
    python3-venv \
    python3-colcon-common-extensions \
    python3-rosdep \
    python3-argcomplete \
    build-essential \
    cmake \
    git \
    # I2C and GPIO tools
    i2c-tools \
    libi2c-dev \
    python3-gpiozero \
    # Camera and computer vision
    v4l-utils \
    libv4l-dev \
    libcamera-dev \
    libcamera-tools \
    libcamera-ipa \
    libopencv-dev \
    ros-${ROS_DISTRO}-camera-info-manager \
    ros-${ROS_DISTRO}-cv-bridge \
    ros-${ROS_DISTRO}-diagnostic-msgs \
    ros-${ROS_DISTRO}-image-view \
    python3-opencv \
    gpiod \
    libgpiod-dev \
    pkg-config \
    python3-libgpiod \
    python3-smbus2 \
    python3-lgpio \
    # extra std ros2 msgs
    ros-${ROS_DISTRO}-vision-msgs \
    ros-${ROS_DISTRO}-message-filters \
    # YAML parsing
    ros-${ROS_DISTRO}-yaml-cpp-vendor \
    libyaml-cpp-dev \
    # RQt tools may be commented out if using Foxglove Bridge instead. 
    # ros-${ROS_DISTRO}-rqt \
    # ros-${ROS_DISTRO}-rqt-graph \
    # Foxglove Bridge (instead of RQt) may be commented out if using RQt instead
    ros-${ROS_DISTRO}-foxglove-bridge \
    # gazebo
    # ros-${ROS_DISTRO}-ros-gz \
    # demo_nodes 
    # ros-${ROS_DISTRO}-demo-nodes-cpp \
    # ros-${ROS_DISTRO}-demo-nodes-py \
    ros-${ROS_DISTRO}-generate-parameter-library \
    # description tools
    ros-${ROS_DISTRO}-xacro \
    ros-${ROS_DISTRO}-joint-state-publisher-gui \
    && locale-gen en_US en_US.UTF-8 \
    && update-locale LC_ALL=en_US.UTF-8 LANG=en_US.UTF-8 \
    && rm -rf /var/lib/apt/lists/*

# Build camera_ros against Ubuntu system libcamera.
#
# ROS-packaged libcamera 0.7.2 fails to initialize
# the IPA worker under Docker's default seccomp profile:
# clone3() returns ENOSYS.
#
# Validated configuration:
# camera_ros 0.7.0 + Ubuntu libcamera 0.7.0.

RUN mkdir -p /opt/camera_ws/src \
    && git clone \
        --branch "${CAMERA_ROS_VERSION}" \
        --depth 1 \
        https://github.com/christianrauch/camera_ros.git \
        /opt/camera_ws/src/camera_ros \
    && /bin/bash -c '\
        set -e; \
        source "/opt/ros/${ROS_DISTRO}/setup.bash"; \
        cd /opt/camera_ws; \
        test "$(pkg-config --modversion libcamera)" = "0.7.0"; \
        CMAKE_BUILD_PARALLEL_LEVEL=2 colcon build \
            --merge-install \
            --packages-select camera_ros \
            --executor sequential \
            --event-handlers console_direct+ \
            --cmake-args \
                -DCMAKE_BUILD_TYPE=Release \
                -DBUILD_TESTING=OFF'


# Build NCNN CPU inference runtime from source.
# Model export is performed on the development machine.
# No Ultralytics, PyTorch or Vulkan runtime required.

RUN git clone \
        --branch "${NCNN_VERSION}" \
        --depth 1 \
        https://github.com/Tencent/ncnn.git \
        /tmp/ncnn \
    && cmake \
        -S /tmp/ncnn \
        -B /tmp/ncnn/build \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/opt/ncnn \
        -DCMAKE_INSTALL_LIBDIR=lib \
        -DNCNN_SHARED_LIB=ON \
        -DNCNN_OPENMP=ON \
        -DNCNN_VULKAN=OFF \
        -DNCNN_INSTALL_SDK=ON \
        -DNCNN_BUILD_TOOLS=OFF \
        -DNCNN_BUILD_EXAMPLES=OFF \
        -DNCNN_BUILD_BENCHMARK=OFF \
        -DNCNN_BUILD_TESTS=OFF \
        -DNCNN_PYTHON=OFF \
        -DNCNN_VERSION="${NCNN_VERSION}" \
    && cmake --build /tmp/ncnn/build \
        --parallel "${NCNN_BUILD_JOBS}" \
    && cmake --install /tmp/ncnn/build \
    && echo "/opt/ncnn/lib" \
        > /etc/ld.so.conf.d/ncnn.conf \
    && ldconfig \
    && test -f /opt/ncnn/lib/cmake/ncnn/ncnnConfig.cmake \
    && rm -rf /tmp/ncnn

ENV ncnn_DIR=/opt/ncnn/lib/cmake/ncnn

# Shared Python environment for additional PyPI packages
RUN python3 -m venv --system-site-packages /opt/robot-venv \
    && /opt/robot-venv/bin/python -m pip install --no-cache-dir \
        adafruit-circuitpython-vl53l0x \
        adafruit-extended-bus

# Create or reuse non-root user
RUN set -eux; \
    if ! getent group "${USER_GID}" >/dev/null; then \
        groupadd --gid "${USER_GID}" "${USERNAME}"; \
    fi; \
    \
    if getent passwd "${USER_UID}" >/dev/null; then \
        EXISTING_USER="$(getent passwd "${USER_UID}" | cut -d: -f1)"; \
        if [ "${EXISTING_USER}" != "${USERNAME}" ]; then \
            usermod -l "${USERNAME}" "${EXISTING_USER}"; \
        fi; \
        usermod -d "/home/${USERNAME}" -m "${USERNAME}"; \
        usermod -g "${USER_GID}" "${USERNAME}"; \
    else \
        useradd \
            --uid "${USER_UID}" \
            --gid "${USER_GID}" \
            --create-home \
            --shell /bin/bash \
            "${USERNAME}"; \
    fi; \
    \
    echo "${USERNAME} ALL=(root) NOPASSWD:ALL" \
        > "/etc/sudoers.d/${USERNAME}"; \
    chmod 0440 "/etc/sudoers.d/${USERNAME}"

# Workspace and permissions
RUN mkdir -p /ros2-ws/src \
    && chown -R "${USER_UID}:${USER_GID}" /ros2-ws

# Install entrypoint with a fixed path => does not work on NTFS ssd
# COPY entrypoint.sh /usr/local/bin/ros-entrypoint
# RUN chmod +x /usr/local/bin/ros-entrypoint

# Copy entrypoint with explicit executable permissions => 
COPY --chmod=755 entrypoint.sh /usr/local/bin/ros-entrypoint 

# Configure interactive shell
RUN echo "source /opt/ros/${ROS_DISTRO}/setup.bash" \
        >> "/home/${USERNAME}/.bashrc" \
    && echo 'source /opt/camera_ws/install/local_setup.bash' \
        >> "/home/${USERNAME}/.bashrc" \
    && echo '[ -f /usr/share/colcon_argcomplete/hook/colcon-argcomplete.bash ] && source /usr/share/colcon_argcomplete/hook/colcon-argcomplete.bash' \
        >> "/home/${USERNAME}/.bashrc"

WORKDIR /ros2-ws

USER ${USERNAME}

# Update rosdep as non-root user
RUN rosdep update

ENTRYPOINT ["/usr/local/bin/ros-entrypoint"]
CMD ["bash"]
