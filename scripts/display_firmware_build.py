"""PlatformIO post-link image sealing."""
import sys
from pathlib import Path
Import('env')
sys.path.insert(0, str(Path(env.subst('$PROJECT_DIR')) / 'scripts'))
from display_firmware import patch_image


def seal(source, target, env):
    patch_image(str(target[0]))


env.AddPostAction('$BUILD_DIR/${PROGNAME}.bin', seal)
