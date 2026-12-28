"""Prints what the game's compiled code depends on: the manifest, the layer's version, and our changes to its headers and its converter. Changes to the rest
of the layer leave it alone, so a PS5 that has built the game keeps that build. Usage: game_key.py <manifest> <layer patch> <layer version>. GPL-3.0-or-later."""
import hashlib,re,sys
SAME={'6e912675fd6d1ea276232701d08e9e4f735efae492a4ab05ed7bcca3a1ef07d2':'bd06806d84f01e9f3235d5af6e96a4294769e5a445bbd1b9c2cb3227d04cacb4'}   # the key the first release used for this very state
m=open(sys.argv[1]).read(); m=re.sub(r'(?m)^game_root = .*','game_root = ""',m); m=re.sub(r'(?m)^file_path = .*','file_path = ""',m)
p=''.join(re.sub(r'(?m)^index .*\n','',x) for x in re.split(r'(?m)^(?=diff --git )',open(sys.argv[2]).read()) if re.match(r'diff --git a/(include|src/codegen|src/rexglue)/',x))
h=hashlib.sha256('\0'.join((m,p,sys.argv[3])).encode()).hexdigest(); print(SAME.get(h,h)+'  -')
