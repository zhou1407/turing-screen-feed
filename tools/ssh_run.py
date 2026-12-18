#!/usr/bin/env python3
"""Small Paramiko wrapper for the authorized H69K deployment.
Password is read only from the TS_ROUTER_PASS environment variable."""
import argparse, base64, os, select, stat, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "pydeps"))
import paramiko

def connect(args):
    password = os.environ.get("TS_ROUTER_PASS")
    if not password:
        raise SystemExit("TS_ROUTER_PASS is required")
    c = paramiko.SSHClient()
    c.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    c.connect(args.host, port=args.port, username=args.user, password=password,
              look_for_keys=False, allow_agent=False, timeout=12, banner_timeout=15, auth_timeout=15)
    c.get_transport().set_keepalive(5)
    fp = c.get_transport().get_remote_server_key().get_fingerprint()
    print("[ssh] connected to %s as %s; host-key md5 %s" % (args.host, args.user, fp.hex() if isinstance(fp, bytes) else fp), file=sys.stderr)
    return c

def run(client, command, timeout):
    chan = client.get_transport().open_session()
    chan.exec_command(command)
    deadline = time.monotonic() + timeout
    out = bytearray(); err = bytearray()
    while True:
        while chan.recv_ready():
            chunk = chan.recv(32768)
            if not chunk: break
            out.extend(chunk)
        while chan.recv_stderr_ready():
            chunk = chan.recv_stderr(32768)
            if not chunk: break
            err.extend(chunk)
        if chan.exit_status_ready():
            while chan.recv_ready(): out.extend(chan.recv(32768))
            while chan.recv_stderr_ready(): err.extend(chan.recv_stderr(32768))
            break
        if time.monotonic() > deadline:
            chan.close()
            sys.stdout.buffer.write(out); sys.stdout.buffer.flush()
            sys.stderr.buffer.write(err); sys.stderr.buffer.flush()
            print("\n[ssh] command timed out after %.1fs" % timeout, file=sys.stderr)
            return 124
        select.select([chan], [], [], 0.1)
    code = chan.recv_exit_status()
    sys.stdout.buffer.write(out); sys.stdout.buffer.flush()
    sys.stderr.buffer.write(err); sys.stderr.buffer.flush()
    chan.close()
    return code

def upload_blob(client, data, remote, mode):
    tmp = "%s.uploading-%d" % (remote, os.getpid())
    cmd = "umask 022; base64 -d > '%s' && chmod %o '%s' && mv '%s' '%s' && wc -c < '%s'" % (tmp, mode, tmp, tmp, remote, remote)
    chan = client.get_transport().open_session()
    chan.exec_command(cmd)
    blob = base64.b64encode(data) + b"\n"
    for i in range(0, len(blob), 32768):
        chan.sendall(blob[i:i + 32768])
    chan.shutdown_write()
    deadline = time.monotonic() + 60
    out = bytearray(); err = bytearray()
    while not chan.exit_status_ready():
        while chan.recv_ready(): out.extend(chan.recv(32768))
        while chan.recv_stderr_ready(): err.extend(chan.recv_stderr(32768))
        if time.monotonic() > deadline:
            chan.close()
            raise SystemExit("upload timeout")
        select.select([chan], [], [], 0.1)
    while chan.recv_ready(): out.extend(chan.recv(32768))
    while chan.recv_stderr_ready(): err.extend(chan.recv_stderr(32768))
    code = chan.recv_exit_status(); chan.close()
    if err: sys.stderr.buffer.write(err)
    if code != 0: raise SystemExit("remote upload failed: exit %d: %s" % (code, out.decode("utf-8", "replace")))
    print("[upload] %s: %s bytes written via SSH (mode %o)" % (remote, out.decode().strip(), mode))
    return 0

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default=os.environ.get("TS_ROUTER_HOST", "192.168.2.1"))
    ap.add_argument("--port", type=int, default=22)
    ap.add_argument("--user", default="root")
    sub = ap.add_subparsers(dest="op", required=True)
    p = sub.add_parser("run"); p.add_argument("--command-file", required=True); p.add_argument("--timeout", type=float, default=45)
    p = sub.add_parser("put"); p.add_argument("--local", required=True); p.add_argument("--remote", required=True); p.add_argument("--mode", type=lambda s: int(s, 8), default=None)
    p = sub.add_parser("get"); p.add_argument("--remote", required=True); p.add_argument("--local", required=True); p.add_argument("--max-bytes", type=int, default=1048576)
    args = ap.parse_args()
    c = connect(args)
    try:
        if args.op == "run":
            with open(args.command_file, "rb") as f: text = f.read().decode("utf-8")
            return run(c, text, args.timeout)
        if args.op == "put":
            with open(args.local, "rb") as f: data = f.read()
            return upload_blob(c, data, args.remote, args.mode if args.mode is not None else 644)
        else:
            raise SystemExit("get is not available on this SFTP-less Dropbear; use run with cat")
    finally:
        c.close()

if __name__ == "__main__":
    sys.exit(main())
