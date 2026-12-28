"""Compiles setup.cpp with the options the layer's own converter is compiled with. Usage: compile_setup.py <source> <object>. GPL-3.0-or-later."""
import os,re,shlex,subprocess,sys
E=os.environ; t=open(E['W']+'/layer/build.ninja').read(); b=t[t.index('rexcodegen-objects.dir/tool_runtime.cpp.o:'):][:6000]
g=lambda k: shlex.split(re.search(r'  %s = (.*)'%k,b)[1]); f=g('FLAGS'); f=[x for x in f[:f.index('-Winvalid-pch')] if x!='-Werror']
sys.exit(subprocess.run([E['SDK']+'/bin/prospero-clang++',*g('DEFINES'),*g('INCLUDES'),'-I'+E['L']+'/src',*f,'-w','-c',sys.argv[1],'-o',sys.argv[2]]).returncode)
