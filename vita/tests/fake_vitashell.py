"""Stands for VitaShell's FTP server, to try vita/installer and vita/tools/send_dump.py without a console: a connection for each file, few commands, and a
file whose transfer is cut is deleted.

usage: fake_vitashell.py <folder for ux0:> [port] [cut: how many of the transfers to break in the middle] [KB/s]"""
import os, random, re, socket, sys, threading, time

root, port = os.path.abspath(sys.argv[1]), int(sys.argv[2]) if len(sys.argv) > 2 else 1337
cuts, rate = [int(sys.argv[3]) if len(sys.argv) > 3 else 0], int(sys.argv[4]) if len(sys.argv) > 4 else 0
log = lambda *a: print(*a, flush=True)


def real(path):
    m = re.match(r"/?(ux0|ur0):/?(.*)", path)
    return os.path.join(root if m[1] == "ux0" else root + "-ur0", *[p for p in m[2].split("/") if p]) if m else None


def serve(c):
    data, rest = None, 0
    say = lambda s: c.sendall((s + "\r\n").encode())
    say("220 FTPVita Server ready.")
    f = c.makefile("rb")
    try:
        for line in f:
            command, _, a = line.decode().strip().partition(" ")
            command = command.upper()
            if command in ("USER", "PASS"): say("230 User logged in!" if command == "PASS" else "331 Username OK, need password b0ss.")
            elif command == "TYPE": say("200 Okay")
            elif command == "PASV":
                data = socket.create_server(("127.0.0.1", 0))
                n = data.getsockname()[1]
                say("227 Entering Passive Mode (192,168,1,65,%d,%d)" % (n >> 8, n & 255))
            elif command == "MKD":
                p = real(a)
                if os.path.isdir(p): say("550 Could not create the directory.")
                else: os.mkdir(p), say("226 Directory created.")
            elif command == "SIZE":
                p = real(a)
                say("213 %d" % os.path.getsize(p) if p and os.path.isfile(p) else "550 The file doesn't exist.")
            elif command == "REST": rest = int(a); say("350 Resuming at %d" % rest)
            elif command == "DELE": os.remove(real(a)); say("226 File deleted.")
            elif command == "RETR":
                say("150 Opening Image mode data transfer.")
                d = data.accept()[0]
                with open(real(a), "rb") as x:
                    x.seek(rest)
                    rest = 0
                    try:
                        while b := x.read(65536): d.sendall(b)
                    except OSError: pass
                d.close()
                say("226 Transfer completed.")
            elif command == "STOR":
                p = real(a)
                if not os.path.isdir(os.path.dirname(p)):
                    say("550 File not found.")
                    continue
                say("150 Opening Image mode data transfer.")
                d = data.accept()[0]
                got, broken, began = 0, cuts[0] > 0 and random.random() < 0.6, time.time()
                with open(p, "wb") as x:
                    while b := d.recv(65536):
                        x.write(b)
                        got += len(b)
                        if broken and got > 200000: break
                        if rate and got / 1024 > rate * (time.time() - began): time.sleep(got / 1024 / rate - (time.time() - began))
                d.close()
                if broken:
                    cuts[0] -= 1
                    os.remove(p)
                    log("cut", a, got)
                    return c.close()
                log("stored", a, got)
                say("226 Transfer completed.")
            else: say("502 Sorry, command not implemented. :(")
    except OSError as e:
        log("gone:", e)


s = socket.create_server(("127.0.0.1", port))
log("listening on", port)
while True: threading.Thread(target=serve, args=(s.accept()[0],), daemon=True).start()
