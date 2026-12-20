#!/usr/bin/python3
"""Lab only. Run in the private WIM staging directory with the pinned INF."""
import hivex, struct

def child(h, n, k):
    return h.node_get_child(n, k) or h.node_add_child(n, k)

def val(h, n, k, t, b):
    if t == 1:
        b = (b + '\x00').encode('utf-16le')
    if t == 4:
        b = struct.pack('<I', b)
    h.node_set_value(n, dict(key=k, t=t, value=b))
h = hivex.Hivex('SYSTEM', write=True)
cs = child(h, h.root(), 'ControlSet001')
s = child(h, child(h, cs, 'Services'), 'viostor')
for k, v in {'Start': 0, 'Type': 1, 'ErrorControl': 1}.items():
    val(h, s, k, 4, v)
for k, v in {'Group': 'SCSI miniport', 'ImagePath': 'System32\\drivers\\viostor.sys', 'DisplayName': 'VirtIO Storage'}.items():
    val(h, s, k, 1, v)
val(h, child(h, s, 'Parameters'), 'BusType', 4, 1)
c = child(h, child(h, cs, 'Control'), 'CriticalDeviceDatabase')
for d in ['1042', '1001']:
    n = child(h, c, 'pci#ven_1af4&dev_' + d)
    val(h, n, 'Service', 1, 'viostor')
    val(h, n, 'ClassGUID', 1, '{4D36E97B-E325-11CE-BFC1-08002BE10318}')
h.commit('SYSTEM.new')
h = hivex.Hivex('SYSTEM.new', write=True)
s = h.root()
for k in ['ControlSet001', 'Services', 'viostor', 'Parameters']:
    s = h.node_get_child(s, k)
val(h, child(h, s, 'PnpInterface'), '5', 4, 1)
for k, v in [('DmaRemappingCompatible', 0), ('DisableCompletionPoll', 0), ('PollIntervalUs', 1000)]:
    val(h, s, k, 4, v)
h.commit('SYSTEM.pnp')
import datetime, hashlib, pathlib
h = hivex.Hivex('SYSTEM.pnp', write=True)

def node(n, *keys):
    for k in keys:
        n = child(h, n, k)
    return n

def put(n, k, v):
    if isinstance(v, list):
        val(h, n, k, 7, ('\x00'.join(v) + '\x00\x00').encode('utf-16le'))
    else:
        val(h, n, k, 1 if isinstance(v, str) else 4 if isinstance(v, int) else 3, v)
db = node(h.root(), 'DriverDatabase')
inf = 'viostor.inf'
pkg = inf + '_arm64_' + hashlib.sha256(pathlib.Path('storage/viostor.inf').read_bytes()).hexdigest()[:16]
p = node(db, 'DriverPackages', pkg)
for k, v in {'': inf, 'Provider': 'Red Hat, Inc.', 'Version': bytes.fromhex('ffff0c00000000007be9364d25e3ce11bfc108002be10318') + struct.pack('<Q4H', (datetime.date(2025, 11, 10) - datetime.date(1601, 1, 1)).days * 864000000000, 29300, 104, 102, 100) + bytes(8)}.items():
    put(p, k, v)
i = node(db, 'DriverInfFiles', inf)
for k, v in {'': [pkg], 'Active': pkg, 'Configurations': ['scsi_inst']}.items():
    put(i, k, v)
c = node(p, 'Configurations', 'scsi_inst')
for k, v in {'Service': 'viostor', 'ConfigScope': 3967, 'ConfigFlags': 0}.items():
    put(c, k, v)
put(node(c, 'Services', 'viostor', 'Parameters', 'PnpInterface'), '5', 1)
put(node(c, 'Device', 'Interrupt Management', 'MessageSignaledInterruptProperties'), 'MSISupported', 0)
for d in ('1042', '1001'):
    ident = 'VEN_1AF4&DEV_' + d
    put(node(db, 'DeviceIds', 'PCI', ident), inf, bytes.fromhex('01ff0000'))
    desc = node(p, 'Descriptors', 'PCI', ident)
    for k, v in {'Configuration': 'scsi_inst', 'Manufacturer': 'Red Hat, Inc.', 'Description': 'VirtIO Storage'}.items():
        put(desc, k, v)
put(node(h.root(), 'ControlSet001', 'Services', 'viostor'), 'Owners', [inf])
h.commit('SYSTEM.bind')
