# The image of the debian runner's ubuntu-latest jobs (runner.yaml): Gitea's runner image with
# what the Linux job installs (build.yml), so that its apt-get step finds it there and skips, and
# ccache, through which the ESP32 job compiles (platforms/esp32/ccache.py; runner.yaml's volume).
# deploy.sh builds it on debian as sr-ci-ubuntu, pulling the newest base each time.
FROM docker.gitea.com/runner-images:ubuntu-latest
RUN apt-get update \
    && apt-get install -y libx11-dev libxext-dev libxrender-dev libxi-dev clang llvm \
       libclang-rt-dev ccache \
    && rm -rf /var/lib/apt/lists/*
