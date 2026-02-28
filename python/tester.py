#!python3
#import faulthandler
#faulthandler.enable()

import tracemalloc
tracemalloc.start()

import time
import os
import lsof
import IPython

f=open("compile_commands.json", mode="r")

print("Mypid is ", os.getpid())
print("module is ", lsof.__file__)
#res = lsof.list_one_process()

print("Fileno", f.fileno())
#for r in res:
#    print(r)

l = f.readline()
f.close()
#print("sleeping")
#time.sleep(10000)
print("done")

lsof.context()
#IPython.embed()
