"""Add the invite domain to the entitlements from a decoded provisioning profile."""

import plistlib
import sys


entitlements = plistlib.loads(sys.stdin.buffer.read())["Entitlements"]
if entitlements.get("application-identifier") != "7GFCSF3JE2.com.muchq.wordchains":
    sys.exit("Expected a provisioning profile for the Word Chains App Store app.")

associated_domains = "com.apple.developer.associated-domains"
invite_domain = "applinks:wordchains.uk"
allowed = entitlements.get(associated_domains, [])
if not any(domain in allowed for domain in ("*", "applinks:*", invite_domain)):
    sys.exit("Enable Associated Domains for Word Chains and refresh IOS_PROVISIONING_PROFILE.")

entitlements[associated_domains] = [invite_domain]
plistlib.dump(entitlements, sys.stdout.buffer)
