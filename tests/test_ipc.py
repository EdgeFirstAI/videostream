import ctypes
import errno
import gc
import os
import socket
import struct
import subprocess
import sys
import textwrap
import threading
import time
import pytest
from videostream import Client, Host, Frame
from videostream.library import lib
from pathlib import Path


def test_connect():
    """
    Test basic connection support between host and client.  Tests need to be
    careful to ensure host is ready for client otherwise the client will block
    waiting for the host to be ready, which will never happen.  Later tests add
    threading to the mix to better orchestrate the communications tests.
    """
    h = Host('/tmp/test_connect.vsl')
    assert Path(h.path).exists()
    c = Client(h.path)
    assert c.path == h.path

    h.process()
    assert h.clients_count == 1

    c.disconnect()
    h.process()
    assert h.clients_count == 0


def test_post():
    """
    """
    h = Host('/tmp/test_post.vsl')
    assert Path(h.path).exists()
    c = Client(h.path)
    assert c.path == h.path

    h.process()
    assert h.clients_count == 1

    f1 = Frame(640, 480, fourcc='RGB3')
    f1.alloc()
    assert f1.size == 640 * 480 * 3
    f1_handle = f1.handle

    h.post(f1)
    assert f1._ptr is None
    with pytest.raises(Exception):
        f1.handle
        f1.width
        f1.height
        f1.fourcc

    f2 = c.frame_wait()
    assert f2 is not None
    assert f2._ptr is not None
    assert f2.width == 640
    assert f2.height == 480
    assert f1_handle != f2.handle


linux_only = pytest.mark.skipif(not sys.platform.startswith('linux'),
                                reason='reads /proc/self')

# Clients a blocked call may still be using.
_unreleasable = []


def _socket_inodes():
    """Socket inodes of the descriptors this process has open."""
    inodes = set()
    for fd in os.listdir('/proc/self/fd'):
        try:
            target = os.readlink('/proc/self/fd/%s' % fd)
        except OSError:
            continue
        if target.startswith('socket:'):
            inodes.add(target)
    return inodes


def _call_in_thread(fn, *args):
    """Runs fn on a daemon thread.  Returns the thread and a dict that gets
    'result' or 'error' when fn returns."""
    outcome = {}

    def run():
        try:
            outcome['result'] = fn(*args)
        except Exception as err:
            outcome['error'] = err

    t = threading.Thread(target=run, daemon=True)
    t.start()
    return t, outcome


def _wait_clients(h, count, timeout):
    """Services the host until it has count clients or timeout expires."""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        h.poll(0.05)
        h.process()
        if h.clients_count == count:
            return True
    return h.clients_count == count


def _assert_errno(err, code):
    assert isinstance(err, RuntimeError), repr(err)
    assert os.strerror(code) in str(err), str(err)


@linux_only
def test_wait_timeout_keeps_connection(tmp_path):
    """
    A frame_wait that times out fails with ETIMEDOUT, leaves the client
    connected and opens no new sockets.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    assert h.clients_count == 1

    lib.vsl_client_set_timeout(c._ptr, 0.05)
    gc.collect()
    before = _socket_inodes()

    for _ in range(20):
        with pytest.raises(RuntimeError) as err:
            c.frame_wait()
        _assert_errno(err.value, errno.ETIMEDOUT)
        time.sleep(0.02)
        h.process()

    assert h.clients_count == 1
    assert _socket_inodes() == before


def test_disconnect_while_waiting(tmp_path):
    """
    A disconnect from another thread ends a pending frame_wait with ECANCELED
    well within the client timeout, and the client does not reconnect.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    assert h.clients_count == 1
    lib.vsl_client_set_timeout(c._ptr, 5.0)

    waiter, outcome = _call_in_thread(c.frame_wait)
    time.sleep(0.1)
    start = time.monotonic()
    disc, _ = _call_in_thread(c.disconnect)
    disc.join(2.0)
    waiter.join(2.0)
    if waiter.is_alive() or disc.is_alive():
        _unreleasable.append(c)
    assert not disc.is_alive(), 'disconnect did not return'
    assert not waiter.is_alive(), 'frame_wait did not return'
    assert time.monotonic() - start < 1.0
    _assert_errno(outcome.get('error'), errno.ECANCELED)

    assert _wait_clients(h, 0, 2.0)
    h.poll(0.3)
    h.process()
    assert h.clients_count == 0


def test_disconnect_under_filtered_traffic(tmp_path):
    """
    While the host keeps posting frames the client discards, a disconnect
    returns promptly and ends the pending frame_wait with ECANCELED.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    assert h.clients_count == 1
    lib.vsl_client_set_timeout(c._ptr, 5.0)

    stop = threading.Event()
    posted = [0]

    def post_expired():
        while not stop.is_set():
            f = Frame(16, 16, fourcc='RGB3')
            f.alloc()
            h.post(f, expires=1)
            posted[0] += 1
            h.process()
            time.sleep(0.001)

    poster = threading.Thread(target=post_expired, daemon=True)
    poster.start()
    try:
        waiter, outcome = _call_in_thread(c.frame_wait)
        time.sleep(0.2)
        disc, _ = _call_in_thread(c.disconnect)
        disc.join(2.0)
        waiter.join(2.0)
        if waiter.is_alive() or disc.is_alive():
            _unreleasable.append(c)
        assert posted[0] > 0
        assert not disc.is_alive(), 'disconnect did not return'
        assert not waiter.is_alive(), 'frame_wait did not return'
        _assert_errno(outcome.get('error'), errno.ECANCELED)
    finally:
        stop.set()
        poster.join(2.0)
    assert _wait_clients(h, 0, 2.0)


def test_wait_after_disconnect_reconnects(tmp_path):
    """
    A frame_wait started after disconnect connects to the host again.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    c.disconnect()
    assert _wait_clients(h, 0, 2.0)

    lib.vsl_client_set_timeout(c._ptr, 0.05)
    with pytest.raises(RuntimeError) as err:
        c.frame_wait()
    _assert_errno(err.value, errno.ETIMEDOUT)
    assert _wait_clients(h, 1, 2.0)


def test_wait_after_host_exit_does_not_block_other_threads(tmp_path):
    """
    Without reconnect, frame_wait fails with ECONNRESET when the host goes
    away and with ECONNREFUSED afterwards, and a frame_wait from another
    thread fails too rather than blocking.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    del h
    gc.collect()

    with pytest.raises(RuntimeError) as err:
        c.frame_wait()
    _assert_errno(err.value, errno.ECONNRESET)
    with pytest.raises(RuntimeError) as err:
        c.frame_wait()
    _assert_errno(err.value, errno.ECONNREFUSED)

    t, outcome = _call_in_thread(c.frame_wait)
    t.join(2.0)
    if t.is_alive():
        _unreleasable.append(c)
    assert not t.is_alive(), 'frame_wait blocked'
    _assert_errno(outcome.get('error'), errno.ECONNREFUSED)


@linux_only
def test_timed_out_waits_start_no_threads(tmp_path):
    """
    Creating a client and letting frame_wait time out repeatedly starts no
    threads in the calling process.
    """
    script = textwrap.dedent('''
        import os, sys
        from videostream import Client, Host
        from videostream.library import lib
        def threads():
            return len(os.listdir('/proc/self/task'))
        h = Host(sys.argv[1])
        before = threads()
        c = Client(h.path)
        h.process()
        lib.vsl_client_set_timeout(c._ptr, 0.02)
        peak = before
        for _ in range(25):
            try:
                c.frame_wait()
            except RuntimeError:
                pass
            peak = max(peak, threads())
        sys.stdout.flush()
        print('threads', before, peak, threads(), flush=True)
    ''')
    out = subprocess.run([sys.executable, '-c', script,
                          str(tmp_path / 'host.vsl')],
                         capture_output=True, text=True, timeout=30,
                         check=True).stdout
    line = [ln for ln in out.splitlines() if ln.startswith('threads ')][-1]
    before, peak, after = map(int, line.split()[1:])
    assert peak == before
    assert after == before


def _trylock(frame):
    """Returns (return value, errno) of vsl_frame_trylock on frame."""
    ret = lib.vsl_frame_trylock(frame._ptr)
    return ret, ctypes.get_errno()


def _unlock(frame):
    """Returns (return value, errno) of vsl_frame_unlock on frame."""
    ret = lib.vsl_frame_unlock(frame._ptr)
    return ret, ctypes.get_errno()


def _serial(frame):
    return lib.vsl_frame_serial(frame._ptr)


def _release(frame):
    lib.vsl_frame_release(frame._ptr)
    frame._ptr = None


def _call(fn, *args, timeout=3.0, keep=None):
    """Runs fn on a daemon thread and returns its result.  Fails the test when
    fn does not return within timeout, keeping keep referenced."""
    t, outcome = _call_in_thread(fn, *args)
    t.join(timeout)
    if t.is_alive():
        _unreleasable.append(keep)
        pytest.fail('%s did not return' % getattr(fn, '__name__', fn))
    if 'error' in outcome:
        raise outcome['error']
    return outcome.get('result')


class _Servicer:
    """Services the host's clients on a thread while in a with block."""

    def __init__(self, host):
        self.host = host
        self.stop = threading.Event()
        self.error = None
        self.thread = threading.Thread(target=self.run, daemon=True)

    def run(self):
        try:
            while not self.stop.is_set():
                self.host.poll(0.01)
                self.host.process()
        except Exception as err:
            self.error = err

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *exc):
        self.stop.set()
        self.thread.join(2.0)
        if self.error and not exc[0]:
            raise self.error


def _post(h, expires=0):
    f = Frame(16, 16, fourcc='RGB3')
    f.alloc()
    h.post(f, expires=expires)


def _expires_in(seconds):
    return lib.vsl_timestamp() + int(seconds * 1e9)


def _wait_past(deadline_ns, margin=0.1):
    while lib.vsl_timestamp() < deadline_ns:
        time.sleep(0.01)
    time.sleep(margin)


def _fd_count():
    return len(os.listdir('/proc/self/fd'))


def test_trylock_reports_expired_frame(tmp_path):
    """
    vsl_frame_trylock on a frame the host has already expired fails with
    ESTALE.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    lib.vsl_client_set_timeout(c._ptr, 2.0)

    expires = _expires_in(1.0)
    _post(h, expires=expires)
    frame = c.frame_wait()
    _wait_past(expires)
    h.process()

    with _Servicer(h):
        assert _call(_trylock, frame, keep=c) == (-1, errno.ESTALE)


def test_trylock_waits_for_reply(tmp_path):
    """
    vsl_frame_trylock fails with ETIMEDOUT when the host does not reply within
    the client timeout.  A later trylock and unlock on the same frame succeed
    once the host replies.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    lib.vsl_client_set_timeout(c._ptr, 0.1)

    _post(h)
    frame = c.frame_wait()

    start = time.monotonic()
    assert _call(_trylock, frame, keep=c) == (-1, errno.ETIMEDOUT)
    assert time.monotonic() - start >= 0.09

    lib.vsl_client_set_timeout(c._ptr, 2.0)
    with _Servicer(h):
        assert _call(_trylock, frame, keep=c)[0] == 0
        assert _call(_unlock, frame, keep=c)[0] == 0


def test_frames_received_during_trylock_are_kept(tmp_path):
    """
    A frame the host sends while vsl_frame_trylock waits for its reply is
    returned by the next frame_wait.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    lib.vsl_client_set_timeout(c._ptr, 1.0)

    _post(h)
    first = c.frame_wait()
    _post(h)

    with _Servicer(h):
        assert _call(_trylock, first, keep=c)[0] == 0
        lib.vsl_client_set_timeout(c._ptr, 0.2)
        second = _call(c.frame_wait, keep=c)
        assert _serial(second) == _serial(first) + 1
        assert _call(_unlock, first, keep=c)[0] == 0


@linux_only
def test_frames_beyond_queue_during_trylock(tmp_path):
    """
    When more frames arrive during vsl_frame_trylock than the client keeps,
    the following frame_wait calls return the newest frames in order and the
    dropped frames' descriptors are closed.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    lib.vsl_client_set_timeout(c._ptr, 2.0)

    _post(h)
    first = c.frame_wait()
    base = _serial(first)
    gc.collect()
    fds = _fd_count()

    expires = _expires_in(1.0)
    for _ in range(12):
        _post(h, expires=expires)

    with _Servicer(h):
        assert _call(_trylock, first, keep=c)[0] == 0

    lib.vsl_client_set_timeout(c._ptr, 0.2)
    serials = []
    while True:
        try:
            f = c.frame_wait()
        except RuntimeError:
            break
        serials.append(_serial(f))
        _release(f)

    assert serials, 'no frame kept'
    assert serials == sorted(set(serials))
    assert serials[-1] == base + 12
    assert len(serials) < 12

    _wait_past(expires)
    h.process()
    gc.collect()
    assert _fd_count() == fds


def test_disconnect_cancels_trylock(tmp_path):
    """
    A disconnect from another thread ends a vsl_frame_trylock waiting for the
    host's reply with ECANCELED.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    lib.vsl_client_set_timeout(c._ptr, 5.0)

    _post(h)
    frame = c.frame_wait()

    locker, outcome = _call_in_thread(_trylock, frame)
    time.sleep(0.1)
    start = time.monotonic()
    _call(c.disconnect, keep=c)
    locker.join(2.0)
    if locker.is_alive():
        _unreleasable.append(c)
    assert not locker.is_alive(), 'trylock did not return'
    assert time.monotonic() - start < 1.0
    assert outcome.get('result') == (-1, errno.ECANCELED)


def test_disconnect_cancels_unlock(tmp_path):
    """
    A disconnect from another thread ends a vsl_frame_unlock waiting for the
    host's reply with ECANCELED.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    lib.vsl_client_set_timeout(c._ptr, 5.0)

    _post(h)
    frame = c.frame_wait()
    with _Servicer(h):
        assert _call(_trylock, frame, keep=c)[0] == 0

    unlocker, outcome = _call_in_thread(_unlock, frame)
    time.sleep(0.1)
    start = time.monotonic()
    _call(c.disconnect, keep=c)
    unlocker.join(2.0)
    if unlocker.is_alive():
        _unreleasable.append(c)
    assert not unlocker.is_alive(), 'unlock did not return'
    assert time.monotonic() - start < 1.0
    assert outcome.get('result') == (-1, errno.ECANCELED)


def test_wait_ignores_late_reply(tmp_path):
    """
    A reply to a vsl_frame_trylock that timed out does not make a later
    frame_wait fail.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    lib.vsl_client_set_timeout(c._ptr, 2.0)

    expires = _expires_in(1.0)
    _post(h, expires=expires)
    frame = c.frame_wait()
    _wait_past(expires)
    h.process()

    lib.vsl_client_set_timeout(c._ptr, 0.1)
    assert _call(_trylock, frame, keep=c) == (-1, errno.ETIMEDOUT)
    h.process()
    _post(h)

    lib.vsl_client_set_timeout(c._ptr, 1.0)
    assert _call(c.frame_wait, keep=c) is not None


def test_late_unlock_reply_is_not_taken_for_next_reply(tmp_path):
    """
    After vsl_frame_unlock times out, the host's late reply to it is not
    taken as the reply to the next vsl_frame_trylock, and the client stays
    connected.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    lib.vsl_client_set_timeout(c._ptr, 2.0)

    expires = _expires_in(1.0)
    _post(h, expires=expires)
    _post(h)
    short = c.frame_wait()
    kept = c.frame_wait()

    with _Servicer(h):
        assert _call(_trylock, kept, keep=c)[0] == 0

    lib.vsl_client_set_timeout(c._ptr, 0.1)
    assert _call(_unlock, kept, keep=c) == (-1, errno.ETIMEDOUT)

    _wait_past(expires)
    h.process()

    lib.vsl_client_set_timeout(c._ptr, 2.0)
    with _Servicer(h):
        assert _call(_trylock, short, keep=c) == (-1, errno.ESTALE)
        assert h.clients_count == 1


def test_late_grant_for_released_frame_is_unlocked(tmp_path):
    """
    When the host grants a vsl_frame_trylock that timed out after the client
    has released the frame, the client unlocks it so the host can expire it.
    """
    h = Host(tmp_path / 'host.vsl')
    c1 = Client(h.path)
    c2 = Client(h.path)
    h.process()
    h.process()
    assert h.clients_count == 2

    expires = _expires_in(1.0)
    _post(h, expires=expires)
    f1 = c1.frame_wait()
    f2 = c2.frame_wait()

    lib.vsl_client_set_timeout(c1._ptr, 2.0)
    with _Servicer(h):
        assert _call(_trylock, f1, keep=c1)[0] == 0
        assert _call(_unlock, f1, keep=c1)[0] == 0

    lib.vsl_client_set_timeout(c1._ptr, 0.1)
    assert _call(_trylock, f1, keep=c1) == (-1, errno.ETIMEDOUT)
    _call(_release, f1, keep=c1)
    h.process()

    _post(h)
    lib.vsl_client_set_timeout(c1._ptr, 2.0)
    lib.vsl_client_set_timeout(c2._ptr, 2.0)
    with _Servicer(h):
        assert _call(c1.frame_wait, keep=c1) is not None
        _wait_past(expires)
        assert _call(_trylock, f2, keep=c2) == (-1, errno.ESTALE)


_EVENT = struct.Struct('=i4x6qiIiiqQqi4x')
_CONTROL = struct.Struct('=i4xq')
_TRYLOCK, _UNLOCK = 0, 1
_ERROR_EXPIRED, _ERROR_INVALID_CONTROL = 1, 2


def _event(serial=0, error=0, locked=0, request=None):
    pts, dts = (request[1], request[0] + 1) if request else (0, 0)
    return _EVENT.pack(error, serial, serial, 0, pts, dts, 0, locked,
                       0, 0, 0, 0, 0, 0, 0)


def _grant(message, serial):
    if message == _TRYLOCK:
        return _event(locked=1, request=(message, serial))
    return _event(request=(message, serial))


class _ScriptedHost:
    """A host on @p path that answers each control message with
    reply(message, serial), sending nothing when it returns None.  Records
    the messages it receives and serves one connection at a time."""

    def __init__(self, path, reply=_grant):
        self.reply = reply
        self.received = []
        self.connections = 0
        self.conn = None
        self.connected = threading.Event()
        self.stop = threading.Event()
        self.memfd = os.memfd_create('frame')
        os.ftruncate(self.memfd, 64)
        self.listener = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        self.listener.bind(str(path))
        self.listener.listen(1)
        self.listener.settimeout(0.01)
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def run(self):
        while not self.stop.is_set():
            try:
                conn, _ = self.listener.accept()
            except socket.timeout:
                continue
            conn.settimeout(0.01)
            self.conn = conn
            self.connections += 1
            self.connected.set()
            with conn:
                self.serve(conn)
            self.conn = None

    def serve(self, conn):
        while not self.stop.is_set() and self.conn is conn:
            try:
                data = conn.recv(_CONTROL.size)
            except socket.timeout:
                continue
            except OSError:
                return
            if not data:
                return
            message, serial = _CONTROL.unpack(data)
            self.received.append((message, serial))
            reply = self.reply(message, serial)
            if reply is not None:
                conn.send(reply)

    def send_frame(self, serial):
        """Sends frame @p serial on the current connection."""
        assert self.connected.wait(2.0)
        fds = struct.pack('=i', self.memfd)
        self.conn.sendmsg([_event(serial)],
                          [(socket.SOL_SOCKET, socket.SCM_RIGHTS, fds)])

    def drop(self):
        """Closes the current connection."""
        conn, self.conn = self.conn, None
        self.connected.clear()
        conn.shutdown(socket.SHUT_RDWR)

    def close(self):
        self.stop.set()
        self.thread.join(2.0)
        self.listener.close()
        os.close(self.memfd)


@pytest.fixture
def scripted_host(tmp_path):
    hosts = []

    def start(reply=_grant):
        hosts.append(_ScriptedHost(tmp_path / 'host.vsl', reply))
        return hosts[-1]

    yield start
    for h in hosts:
        h.close()


@linux_only
def test_retry_after_lost_trylock_reply_asks_host(scripted_host):
    """
    When the host drops its reply to a vsl_frame_trylock, the client unlocks
    the frame once a later reply shows the reply was lost, and a retried
    vsl_frame_trylock asks the host again.
    """
    dropped = []

    def reply(message, serial):
        if message == _TRYLOCK and serial == 1:
            if not dropped:
                dropped.append(serial)
                return None
            return _event(error=_ERROR_EXPIRED, request=(message, serial))
        if message == _TRYLOCK:
            return _grant(message, serial)
        return _event(error=_ERROR_INVALID_CONTROL, request=(message, serial))

    h = scripted_host(reply)
    c = Client(h.listener.getsockname())
    lib.vsl_client_set_timeout(c._ptr, 0.2)
    h.send_frame(1)
    h.send_frame(2)
    f1 = _call(c.frame_wait, keep=c)
    f2 = _call(c.frame_wait, keep=c)

    assert _call(_trylock, f1, keep=c) == (-1, errno.ETIMEDOUT)
    assert _call(_trylock, f2, keep=c)[0] == 0
    assert _call(_trylock, f1, keep=c) == (-1, errno.ESTALE)
    assert h.received == [(_TRYLOCK, 1), (_TRYLOCK, 2), (_UNLOCK, 1),
                          (_TRYLOCK, 1)]


@linux_only
def test_unlock_and_release_after_timed_out_trylock_unlock(scripted_host):
    """
    vsl_frame_unlock and vsl_frame_release on a frame whose vsl_frame_trylock
    timed out send an unlock, so a grant the host made is released.
    """
    h = scripted_host(lambda m, s: None if m == _TRYLOCK else _grant(m, s))
    c = Client(h.listener.getsockname())
    lib.vsl_client_set_timeout(c._ptr, 0.1)
    h.send_frame(1)
    h.send_frame(2)
    f1 = _call(c.frame_wait, keep=c)
    f2 = _call(c.frame_wait, keep=c)

    assert _call(_trylock, f1, keep=c) == (-1, errno.ETIMEDOUT)
    assert _call(_unlock, f1, keep=c)[0] == 0
    assert _call(_trylock, f2, keep=c) == (-1, errno.ETIMEDOUT)
    _call(_release, f2, keep=c)

    deadline = time.monotonic() + 2.0
    while len(h.received) < 4 and time.monotonic() < deadline:
        time.sleep(0.01)
    assert h.received == [(_TRYLOCK, 1), (_UNLOCK, 1), (_TRYLOCK, 2),
                          (_UNLOCK, 2)]


@linux_only
def test_trylock_on_frame_from_earlier_connection_is_stale(scripted_host):
    """
    After the client connects again, vsl_frame_trylock on a frame from the
    earlier connection fails with ESTALE without asking the host, and a lock
    on a new frame with the same serial does not mark the earlier frame.
    """
    h = scripted_host()
    c = Client(h.listener.getsockname())
    lib.vsl_client_set_timeout(c._ptr, 1.0)
    h.send_frame(1)
    old = _call(c.frame_wait, keep=c)

    h.drop()
    with pytest.raises(RuntimeError):
        _call(c.frame_wait, keep=c)
    t, outcome = _call_in_thread(c.frame_wait)
    assert h.connected.wait(2.0)
    h.send_frame(1)
    t.join(2.0)
    new = outcome['result']
    assert h.connections == 2

    assert _call(_trylock, old, keep=c) == (-1, errno.ESTALE)
    assert _call(_trylock, new, keep=c)[0] == 0
    assert _call(_unlock, old, keep=c)[0] == 0
    assert _call(_unlock, new, keep=c)[0] == 0
    assert h.received == [(_TRYLOCK, 1), (_UNLOCK, 1)]


@linux_only
def test_unanswered_requests_reset_connection(scripted_host):
    """
    When the host leaves every request slot unanswered, vsl_frame_trylock
    closes the connection and fails with ECONNRESET, and the next
    vsl_frame_wait connects again.
    """
    answer = threading.Event()
    h = scripted_host(
        lambda m, s: _grant(m, s) if answer.is_set() or m == _UNLOCK else None)
    c = Client(h.listener.getsockname())
    lib.vsl_client_set_timeout(c._ptr, 0.02)

    frames, results = [], []
    for serial in range(1, 18):
        h.send_frame(serial)
        frames.append(_call(c.frame_wait, keep=c))
        results.append(_call(_trylock, frames[-1], keep=c))
        if results[-1][1] == errno.ECONNRESET:
            break
    assert results[:-1] == [(-1, errno.ETIMEDOUT)] * 16
    assert results[-1] == (-1, errno.ECONNRESET)

    answer.set()
    lib.vsl_client_set_timeout(c._ptr, 1.0)
    t, outcome = _call_in_thread(c.frame_wait)
    deadline = time.monotonic() + 2.0
    while h.connections < 2 and time.monotonic() < deadline:
        time.sleep(0.01)
    assert h.connections == 2
    h.send_frame(1)
    t.join(2.0)
    f = outcome['result']
    assert _call(_trylock, f, keep=c)[0] == 0


def test_repeated_trylock_takes_one_lock(tmp_path):
    """
    A second vsl_frame_trylock on a frame the client holds takes no second
    lock: one vsl_frame_unlock lets the host expire the frame.
    """
    h = Host(tmp_path / 'host.vsl')
    c1 = Client(h.path)
    c2 = Client(h.path)
    h.process()
    h.process()
    lib.vsl_client_set_timeout(c1._ptr, 2.0)
    lib.vsl_client_set_timeout(c2._ptr, 2.0)

    expires = _expires_in(1.0)
    _post(h, expires=expires)
    f1 = c1.frame_wait()
    f2 = c2.frame_wait()

    with _Servicer(h):
        assert _call(_trylock, f1, keep=c1)[0] == 0
        assert _call(_trylock, f1, keep=c1)[0] == 0
        assert _call(_unlock, f1, keep=c1)[0] == 0
        _wait_past(expires)
        assert _call(_trylock, f2, keep=c2) == (-1, errno.ESTALE)


def test_release_of_locked_frame_unlocks_it(tmp_path):
    """
    Releasing a frame the client locked unlocks it on the host.
    """
    h = Host(tmp_path / 'host.vsl')
    c1 = Client(h.path)
    c2 = Client(h.path)
    h.process()
    h.process()
    lib.vsl_client_set_timeout(c1._ptr, 2.0)
    lib.vsl_client_set_timeout(c2._ptr, 2.0)

    expires = _expires_in(1.0)
    _post(h, expires=expires)
    f1 = c1.frame_wait()
    f2 = c2.frame_wait()

    with _Servicer(h):
        assert _call(_trylock, f1, keep=c1)[0] == 0
        _call(_release, f1, keep=c1)
        _wait_past(expires)
        assert _call(_trylock, f2, keep=c2) == (-1, errno.ESTALE)


def test_release_of_unlocked_frame_does_not_wait_for_host(tmp_path):
    """
    Releasing a client frame that is not locked returns without waiting for
    the host, and the client keeps receiving frames.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path)
    h.process()
    lib.vsl_client_set_timeout(c._ptr, 5.0)

    _post(h)
    f = c.frame_wait()

    start = time.monotonic()
    _call(_release, f, timeout=6.0, keep=c)
    assert time.monotonic() - start < 1.0

    h.process()
    _post(h)
    lib.vsl_client_set_timeout(c._ptr, 1.0)
    assert _call(c.frame_wait, keep=c) is not None
    assert h.clients_count == 1


@linux_only
def test_frame_release_after_client_release(tmp_path):
    """
    Releasing a frame after its client has been released does not touch freed
    client memory.
    """
    script = textwrap.dedent("""
        import gc, sys, threading
        from videostream import Client, Host, Frame
        from videostream.library import lib
        h = Host(sys.argv[1])
        c = Client(h.path)
        h.process()
        f = Frame(16, 16, fourcc='RGB3')
        f.alloc()
        h.post(f)
        frame = c.frame_wait()
        stop = threading.Event()
        def service():
            while not stop.is_set():
                h.poll(0.01)
                h.process()
        t = threading.Thread(target=service)
        t.start()
        assert lib.vsl_frame_trylock(frame._ptr) == 0
        stop.set()
        t.join()
        del c
        gc.collect()
        junk = [bytearray(4096) for _ in range(256)]
        del frame
        gc.collect()
        print('released', flush=True)
    """)
    env = dict(os.environ, MALLOC_PERTURB_='165')
    result = subprocess.run([sys.executable, '-c', script,
                             str(tmp_path / 'host.vsl')],
                            capture_output=True, text=True, timeout=30,
                            env=env)
    assert result.returncode == 0, result.stderr[-2000:]
    assert 'released' in result.stdout
    assert 'pthread_mutex_lock' not in result.stderr, result.stderr[-2000:]


def test_wait_with_reconnect_times_out_while_host_down(tmp_path):
    """
    With reconnect on and the host gone, frame_wait fails with ETIMEDOUT after
    the client timeout and backs off between connection attempts.
    """
    h = Host(tmp_path / 'host.vsl')
    c = Client(h.path, reconnect=True)
    h.process()
    del h
    gc.collect()
    lib.vsl_client_set_timeout(c._ptr, 0.3)

    cpu = time.process_time()
    start = time.monotonic()
    waiter, outcome = _call_in_thread(c.frame_wait)
    waiter.join(3.0)
    if waiter.is_alive():
        _unreleasable.append(c)
    assert not waiter.is_alive(), 'frame_wait did not return'
    elapsed = time.monotonic() - start
    assert 0.25 <= elapsed < 2.0
    assert time.process_time() - cpu < 0.2
    _assert_errno(outcome.get('error'), errno.ETIMEDOUT)
