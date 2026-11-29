# Picks the app every env builds: SR_APP in the environment, a folder in apps/, or the test app
# (demo) without it:
#
#   SR_APP=hello_2d_world pio run -e T-Display-S3-AMOLED-touch -t upload
#
# The app's folder joins the sources (build_src_filter has the platform's) and the include
# paths, with the sources its sources.txt names outside lib/: PlatformIO builds what is in lib/
# as libraries, when the app includes their headers.

import os

Import("env")

app = os.environ.get("SR_APP", "demo")
project = env.subst("$PROJECT_DIR")
folder = os.path.join(project, "apps", app)
if not os.path.isdir(folder):
    print("app.py: no app in apps/%s (SR_APP)" % app)
    env.Exit(1)

sources = ["+<apps/%s/>" % app]
listed = os.path.join(folder, "sources.txt")
if os.path.isfile(listed):
    with open(listed) as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith("#") and not line.startswith("lib/"):
                sources.append("+<%s>" % line)

env.Append(SRC_FILTER=sources, CPPPATH=[folder])
