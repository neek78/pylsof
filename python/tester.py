#!python3
import faulthandler
faulthandler.enable()

import lsof
print("module is ", lsof.__file__)
res = lsof.list_one_process()

print("RES", res)
