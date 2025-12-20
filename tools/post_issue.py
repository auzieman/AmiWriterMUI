#!/usr/bin/env python3
import argparse
import json
import os
import ssl
import sys
import urllib.error
import urllib.request


def build_payload(args):
    payload = {
        "title": args.title,
        "body": args.body,
    }
    if args.labels:
        payload["labels"] = args.labels
    if args.assignee:
        payload["assignee"] = args.assignee
    return payload


def main():
    parser = argparse.ArgumentParser(
        description="Post an issue to a Gogs repo (SSL verify disabled)."
    )
    parser.add_argument("--base", default=os.environ.get("GOGS_BASE", ""), help="Base URL, e.g. https://dtlab.auzietek.com")
    parser.add_argument("--repo", default=os.environ.get("GOGS_REPO", ""), help="Repo slug, e.g. auzieman/AmiWriterMUI")
    parser.add_argument("--token", required=True, help="Gogs token")
    parser.add_argument("--title", required=True, help="Issue title")
    parser.add_argument("--body", default="", help="Issue body")
    parser.add_argument("--assignee", default="", help="Optional assignee username")
    parser.add_argument("--labels", nargs="*", default=[], type=int, help="Optional label IDs")
    parser.add_argument("--verbose", action="store_true", help="Print request/response info")
    args = parser.parse_args()

    if not args.base or not args.repo:
        print("Missing base/repo. Set GOGS_BASE, GOGS_REPO or pass flags.")
        return 2

    url = f"{args.base.rstrip('/')}/api/v1/repos/{args.repo}/issues"
    data = json.dumps(build_payload(args)).encode("utf-8")
    req = urllib.request.Request(
        url,
        data=data,
        headers={
            "Content-Type": "application/json",
            "Authorization": f"token {args.token}",
        },
        method="POST",
    )

    ctx = ssl._create_unverified_context()
    try:
        with urllib.request.urlopen(req, context=ctx, timeout=30) as resp:
            body = resp.read().decode("utf-8")
            if args.verbose:
                print(f"Status: {resp.status}")
                print(body)
            else:
                print(body)
        return 0
    except urllib.error.HTTPError as err:
        if args.verbose:
            print(f"HTTP error: {err.code}")
        print(err.read().decode("utf-8"))
        return 1
    except Exception as exc:
        print(f"Request failed: {exc}")
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
