import errno
import gc
import os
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
