"""Copies your files of the game to the Vita over VitaShell's FTP server, to ux0:data/ykw2/rom: the dump, in parts Clockwork reads as one
file (vita/src/big_file.h), or the game's code (.suprx), whole. VitaShell deletes a file whose transfer is cut, so only the part being
sent is lost: run this again to go on. The padding at the end of a cartridge dump isn't sent.

usage: send_dump.py <vita ip> <dump.3ds or game.suprx> <name on the Vita, like yw2_eur.3ds> [parts at once]
"""
import ftplib, os, queue, random, socket, struct, sys, threading, time

FOLDER, PART = "/ux0:/data/ykw2/rom", 64 << 20
ip, dump, name = sys.argv[1:4]
whole = name.lower().endswith((".suprx", ".bin"))
workers = int(sys.argv[4]) if len(sys.argv) > 4 else 1  # more was slower over the Vita's Wi-Fi
lock, moved, problems = threading.Lock(), [0], []


def path_of(i):
    return f"{FOLDER}/{name}" if whole else f"{FOLDER}/{name}.{i:03d}"


def connect():
    f = ftplib.FTP()
    f.connect(ip, 1337, timeout=30)
    f.login()
    f.voidcmd("TYPE I")
    return f


def size_of(f, path):
    try:
        return f.size(path) or 0
    except ftplib.error_perm:
        return 0


def useful_size():
    total = os.path.getsize(dump)
    with open(dump, "rb") as f:
        head = f.read(0x200)
    if head[0x100:0x104] != b"NCSD":
        return total
    ends = [sum(struct.unpack_from("<2I", head, 0x120 + 8 * i)) * 0x200 for i in range(8)]
    return min(total, max(ends))


def send_part(f, path, start, size):
    conn = f.transfercmd(f"STOR {path}")
    # the Vita's Wi-Fi answers slowly (over 100 ms): a small send buffer would spend its time waiting
    conn.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 2 << 20)
    with open(dump, "rb") as src, conn:
        src.seek(start)
        while size:
            block = src.read(min(256 << 10, size))
            conn.sendall(block)
            size -= len(block)
            with lock:
                moved[0] += len(block)
        conn.shutdown(socket.SHUT_WR)
    f.voidresp()


def sample_ok(f, path, start, size):
    """reads back 128 KiB somewhere in a part"""
    n = min(size, 128 << 10)
    at = random.randrange(0, size - n + 1)
    conn = f.transfercmd(f"RETR {path}", at or None)
    got = b""
    while len(got) < n:
        block = conn.recv(65536)
        if not block:
            break
        got += block
    conn.close()
    f.close()  # the rest of the part isn't wanted
    with open(dump, "rb") as src:
        src.seek(start + at)
        return got[:n] == src.read(n)


def work(todo):
    f = None
    while True:
        try:
            i, start, size = todo.get_nowait()
        except queue.Empty:
            return
        path = path_of(i)
        for attempt in range(40):
            try:
                f = f or connect()
                if size_of(f, path) != size:
                    send_part(f, path, start, size)
                    if size_of(f, path) != size:
                        raise OSError("the part is short: is the card full?")
                good = sample_ok(f, path, start, size)
                f = None
                if good:
                    break
                g = connect()
                g.sendcmd(f"DELE {path}")
                g.close()
                raise OSError("read back differently")
            except (OSError, EOFError, ftplib.Error) as e:
                print(f"part {i:03d}: {e}; again", flush=True)
                f = None
                time.sleep(8)
        else:
            problems.append(i)


total = useful_size()
parts = [(i, at, min(PART, total - at)) for i, at in enumerate(range(0, total, PART))]
f = connect()
for folder in FOLDER.rsplit("/", 1)[0], FOLDER:
    try:
        f.mkd(folder)
    except ftplib.all_errors:
        pass
if whole and size_of(f, path_of(0)):  # another version of it may be as large
    f.sendcmd(f"DELE {path_of(0)}")
there = sum(size for i, _, size in parts if size_of(f, path_of(i)) == size)
f.close()
print(f"{len(parts)} parts, {total / 1e6:.0f} MB; already there: {there / 1e6:.0f} MB", flush=True)
todo = queue.Queue()
for p in parts:
    todo.put(p)
threads = [threading.Thread(target=work, args=(todo,), daemon=True) for _ in range(workers)]
started = time.time()
for t in threads:
    t.start()
while any(t.is_alive() for t in threads):
    time.sleep(1)
    if int(time.time() - started) % 20 == 0:
        rate = moved[0] / (time.time() - started)
        left = max(0, total - there - moved[0])
        print(f"{(there + moved[0]) * 100 / total:5.1f} %  {rate / 1e6:.2f} MB/s  {left / max(rate, 1) / 60:.0f} min left", flush=True)
if problems:
    sys.exit(f"parts not copied: {problems}")
print(f"done: {len(parts)} parts on the card, sizes and samples checked, {(time.time() - started) / 60:.1f} min")
