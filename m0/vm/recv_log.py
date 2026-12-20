import socket
s = socket.socket()
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(('0.0.0.0', 9999))
s.listen(1)
print('READY', flush=True)
c, a = s.accept()
data = b''
c.settimeout(8)
try:
    while True:
        d = c.recv(65536)
        if not d:
            break
        data += d
except Exception:
    pass
open('/d/roseim/m0/vm/logs/guest-syslog.txt', 'wb').write(data)
print('GOT', len(data), flush=True)
