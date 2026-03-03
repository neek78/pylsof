#!python3
#import faulthandler
#faulthandler.enable()

#import tracemalloc
#tracemalloc.start(25)

import time
import os
#import json
#import pprint 
import sys

import lsof

import code
import IPython
f=open("compile_commands.json", mode="r")

pid = 16761

print("module is ", lsof.__file__)
#res = lsof.list_one_process()

print("Fileno", f.fileno())
#for r in res:
#    print(r)

l = f.readline()
f.close()
#print("sleeping")
#time.sleep(10000)

print("context...")
c = lsof.context()
print("... created")

def doit():
    c.select_pid(pid)
    print("gather...")
    r = c.gather()

    print("begin")
    pprint.pp(r)
    #for i in r:
    #    print(i)
    #   print()

#doit()
IPython.embed()
#code.interact(local=locals())
#del sys.modules['lsof']
print("done2")
