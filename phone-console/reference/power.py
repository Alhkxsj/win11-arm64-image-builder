import hivex


def power(h):
    n = h.root()
    for k in ["ControlSet001", "Control", "Session Manager", "Power"]:
        n = h.node_get_child(n, k)
    return n


h = hivex.Hivex("SYSTEM.cold", write=True)
assert h.value_value(h.node_get_value(power(h), "HiberbootEnabled")) == (
    4,
    bytes([1, 0, 0, 0]),
)
h.node_set_value(power(h), dict(key="HiberbootEnabled", t=4, value=bytes(4)))
h.commit("SYSTEM.stable")
s = hivex.Hivex("SYSTEM.stable")
assert s.value_value(s.node_get_value(power(s), "HiberbootEnabled")) == (4, bytes(4))
