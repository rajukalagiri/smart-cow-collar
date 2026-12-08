import re
class Q(str):
    pass
_tok = re.compile(r'\s*(?:(\()|(\))|"((?:[^"\\]|\\.)*)"|([^\s()"]+))', re.S)
def parse(s):
    stack=[[]]; pos=0
    while True:
        m=_tok.match(s,pos)
        if not m or m.end()==pos: break
        pos=m.end()
        if m.group(1): stack.append([])
        elif m.group(2):
            x=stack.pop(); stack[-1].append(x)
        elif m.group(3) is not None:
            stack[-1].append(Q(m.group(3).replace('\\"','"').replace('\\\\','\\')))
        else: stack[-1].append(m.group(4))
    return stack[0][0]
def dump(x, ind=0):
    if isinstance(x,list):
        simple = all(not isinstance(e,list) for e in x)
        if simple:
            return '(' + ' '.join(dump(e) for e in x) + ')'
        out='(' + ' '.join(dump(e) for e in x if not isinstance(e,list))
        for e in x:
            if isinstance(e,list): out += '\n' + '  '*(ind+1) + dump(e,ind+1)
        return out + ')'
    if isinstance(x,Q):
        return '"' + x.replace('\\','\\\\').replace('"','\\"') + '"'
    if isinstance(x,float):
        return ('%.4f'%x).rstrip('0').rstrip('.')
    return str(x)
def find(x, key):
    return [e for e in x if isinstance(e,list) and e and e[0]==key]
