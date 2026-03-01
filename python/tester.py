#!python3
#import faulthandler
#faulthandler.enable()

import tracemalloc
tracemalloc.start()

import time
import os
import lsof
import IPython
import json
import pprint 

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

def doit():
    print("context...")
    c = lsof.context()
    c.select_pid(os.getpid())
    print("gather...")
    r = c.gather()

    print("begin")
    pprint.pp(r)
    for i in r:
        print(i)
        print()

IPython.embed()
print("done2")
