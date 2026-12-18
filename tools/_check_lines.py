import ast, textwrap, io, sys
sys.stdout.reconfigure(encoding='utf-8')
s=open('turing-screen/tools/luci_v2_e2e.py',encoding='utf-8').read().split('\n')
l=textwrap.dedent(s[27])
print([(i,c,hex(ord(c))) for i,c in enumerate(l) if ord(c)>127 or i>105])
print(ast.parse('p.wait_for_function("abc",timeout=45000)'))
try: ast.parse(l)
except SyntaxError as e: print('offset',e.offset, 'end', getattr(e,'end_offset',None),'text',repr(e.text))