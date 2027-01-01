#!/usr/bin/env python3
"""Replay the PS5 console-side auth handshake over many rounds.

The PS5 re-authenticates a connected device roughly every 57 s (131 rounds in
2 h 05 observed on M4xiGitHub's adapter). This tool replays that exchange
against a licensed controller (Hori 0F0D:0087) or the adapter (046D:C269):

    GET F3 (reset) -> SET F0 x5 (nonce pages, CRC32) -> poll GET F2 -> GET F1 x19

Every round gets a fresh random nonce, and the returned signature is verified
with RSA-PSS/SHA-256 against the public key the device presents. The summary
reports per-round latency and failures so a long run shows whether signing
stays healthy over time. The discriminating test for the 8-minute timeout:
if rounds keep passing past 8 minutes, authentication is stable.

Examples:
  ps5_auth_sim.py --target hori --rounds 5
  ps5_auth_sim.py --target adapter --rounds 0 --interval 57   # PS5 cadence, until Ctrl-C
"""
import argparse
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from auth_probe import (  # noqa: E402
    TARGETS, NONCE_LEN, FeatureReader, crc32, nonce_pages, check_page,
    split_response, verify, open_target, not_found_hint,
)


def run_round(dev, feat, timeout_s, verbose):
    """One full F3/F0x5/F2/F1x19 exchange. Returns (ok, detail, dt_sign_s).

    ok is True/False when the signature can be checked, None when it could
    not be checked (e.g. cryptography not installed).
    """
    nonce = os.urandom(NONCE_LEN)
    nonce_id = os.urandom(1)[0] or 1

    r = feat.get(0xF3, 8)
    if verbose:
        print("  GET F3 -> %s" % r.hex())

    for i, page in enumerate(nonce_pages(nonce, nonce_id)):
        n = dev.send_feature_report(page)
        if verbose:
            print("  SET F0 page %d -> %d" % (i, n))
        if n < 0:
            return False, "SET F0 page %d failed" % i, 0.0

    t_sent = time.time()
    polls = 0
    r = b""
    while True:
        r = feat.get(0xF2, 16)
        polls += 1
        if len(r) >= 3 and r[2] == 0:
            break
        if time.time() - t_sent > timeout_s:
            return False, "no signature after %.1f s (%d polls, last F2 %s)" % (timeout_s, polls, r.hex()), 0.0
        time.sleep(0.01)
    dt_sign = time.time() - t_sent
    if verbose:
        print("  F2 ready after %.0f ms, %d polls: %s" % (dt_sign * 1000, polls, r.hex()))

    resp = b""
    bad = []
    for n in range(19):
        page = feat.get(0xF1, 64)
        crc_ok, id_ok, page_ok = check_page(page, 0xF1, nonce_id, n)
        if not (crc_ok and id_ok and page_ok):
            bad.append((n, crc_ok, id_ok, page_ok))
        resp += page[4:60]

    parts = split_response(resp)
    ok, how = verify(nonce, parts)
    detail = how
    if bad:
        detail += "; F1 page problems: %s" % bad
    return ok, detail, dt_sign


def run(target, rounds, interval, timeout_s, verbose):
    vid, pid = TARGETS[target]
    dev, info = open_target(vid, pid)
    if dev is None:
        print("%04X:%04X not found or not openable (%s)." % (vid, pid, not_found_hint()))
        return 1
    print("opened %04X:%04X %r usage_page=0x%04X" % (vid, pid, info.get("product_string"), info.get("usage_page", 0)))
    feat = FeatureReader(dev)

    n_ok = n_bad = n_unchecked = 0
    latencies = []
    t_start = time.time()
    i = 0
    try:
        while rounds == 0 or i < rounds:
            i += 1
            print("round %d%s:" % (i, " (PS5 cadence ~57 s)" if interval >= 57 else ""))
            try:
                ok, detail, dt_sign = run_round(dev, feat, timeout_s, verbose)
            except (OSError, IOError) as ex:
                print("  device error: %s" % ex)
                n_bad += 1
                break
            if ok is True:
                n_ok += 1
                latencies.append(dt_sign)
            elif ok is False:
                n_bad += 1
            else:
                n_unchecked += 1
            print("  %s - %s%s" % (
                {True: "VALID", False: "NOT VALID", None: "not checked"}[ok],
                detail,
                " (%.0f ms)" % (dt_sign * 1000) if dt_sign else "",
            ))
            if interval and (rounds == 0 or i < rounds):
                try:
                    time.sleep(interval)
                except KeyboardInterrupt:
                    print("\ninterrupted")
                    break
    except KeyboardInterrupt:
        print("\ninterrupted")
    finally:
        dev.close()

    elapsed = time.time() - t_start
    print("\n== summary: %d round(s) in %.0f s - %d valid, %d invalid, %d unchecked ==" % (
        i, elapsed, n_ok, n_bad, n_unchecked))
    if latencies:
        print("signing latency: min %.0f ms, avg %.0f ms, max %.0f ms" % (
            min(latencies) * 1000, sum(latencies) / len(latencies) * 1000, max(latencies) * 1000))
    if n_unchecked and not n_ok:
        return 3
    return 0 if n_bad == 0 else 3


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--target", choices=sorted(TARGETS), required=True)
    ap.add_argument("--rounds", type=int, default=5, help="number of rounds, 0 = until Ctrl-C (default 5)")
    ap.add_argument("--interval", type=float, default=0.0,
                    help="seconds between rounds; use 57 to mimic the PS5 cadence (default 0)")
    ap.add_argument("--timeout", type=float, default=15.0, help="per-round signature timeout in seconds")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args(argv)
    return run(args.target, args.rounds, args.interval, args.timeout, args.verbose)


if __name__ == "__main__":
    sys.exit(main())