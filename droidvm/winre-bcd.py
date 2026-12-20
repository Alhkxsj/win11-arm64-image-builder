#!/usr/bin/python3
"""Prepare an offline BCD copy. Never change the normal OS processor limit."""
import argparse
from pathlib import Path
import hivex

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('source', type=Path)
parser.add_argument('output', type=Path)
parser.add_argument('--boot-once', action='store_true')
args = parser.parse_args()
h = hivex.Hivex(str(args.source), write=True)

def get(node, key):
    child = h.node_get_child(node, key)
    if not child:
        raise ValueError('Missing BCD key ' + key)
    return child

def elements(guid):
    return get(get(get(h.root(), 'Objects'), guid), 'Elements')

def reference(node, key, kind):
    val = h.node_get_value(get(node, key), 'Element')
    typ, data = h.value_value(val)
    guid = data.decode('utf-16-le').rstrip('\0')
    if typ != kind or len(guid) != 38 or not guid.startswith('{'):
        raise ValueError('Expected one object reference in ' + key)
    return guid

def put(node, key, kind, data):
    child = h.node_get_child(node, key) or h.node_add_child(node, key)
    h.node_set_value(child, dict(key='Element', t=kind, value=data))

mgr = elements('{9dea862c-5cdd-4e70-acc1-f32b344d4795}')
os_id = reference(mgr, '23000003', 1)
re_id = reference(elements(os_id), '14000008', 7)
re = elements(re_id)
if re_id.lower() == os_id.lower() or not h.node_get_child(re, '26000022'):
    raise ValueError('Recovery entry is not a separate WinPE loader')
put(re, '25000061', 3, (1).to_bytes(8, 'little'))
if args.boot_once:
    if h.node_get_child(mgr, '24000002'):
        raise ValueError('Existing boot sequence')
    put(mgr, '24000002', 7, (re_id + '\0\0').encode('utf-16-le'))
with args.output.open('xb'):
    pass
h.commit(str(args.output))
print('WinRE', re_id, 'numproc=1, Windows unchanged', os_id)
