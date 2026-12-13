#!/usr/bin/env python3
"""Step Revenant Risen's version on by one, for a push of the code.

0.1.0, 0.1.1 ... 0.1.99, then 0.2.0 ... 0.99.99, then 1.0.0, and so on.
Prints the new version. With --show, only prints the current one."""
import os
import re
import sys

PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'common', 'src', 'rv_version.h')


def main():
    with open(PATH) as f:
        text = f.read()
    m = re.search(r'#define RV_VERSION "(\d+)\.(\d+)\.(\d+)"', text)
    if not m:
        sys.exit('no RV_VERSION in ' + PATH)
    major, minor, patch = (int(g) for g in m.groups())
    if '--show' not in sys.argv[1:]:
        patch += 1
        if patch > 99:
            patch, minor = 0, minor + 1
        if minor > 99:
            minor, major = 0, major + 1
        new = '#define RV_VERSION "%d.%d.%d"' % (major, minor, patch)
        with open(PATH, 'w') as f:
            f.write(text[:m.start()] + new + text[m.end():])
    print('%d.%d.%d' % (major, minor, patch))


if __name__ == '__main__':
    main()
