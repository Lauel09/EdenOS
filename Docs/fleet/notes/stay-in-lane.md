---
name: stay-in-lane
description: Don't act on side remarks; only do eden coordination work the user asked for. ocwatch.py is handled by another model.
metadata:
  type: feedback
---

Do only the coordination work (fleet lanes, reviews, policies) the user asked for. Status remarks like "X done" or "Y is being optimized" are information, not requests. Never touch /Users/solus/Documents/eden/ocwatch.py: another model owns it.

**Why:** 2026-12-10 I misread "Spotlight done optimizing my watch tool" as a request and edited ocwatch.py while another model was working on it; the user was angry ("I NEVER ASKED YOU TO DO THAT... YOU DO YOUR WORK").

**How to apply:** if a message is ambiguous, ask in one line or ignore it; don't start new work outside the fleet. Related: [[eden-worker-workflow]].
