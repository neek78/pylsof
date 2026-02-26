#!python3
import faulthandler
faulthandler.enable()

import lsof
print("module is ", lsof.__file__)
ctx = lsof.context()

print("CTX", ctx)
