import synth
notes = [36, 40, 43, 47, 48, 52, 55, 59] * 40
for i, n in enumerate(notes):
    synth.step(0, i % 64, n, 100 if i % 3 else 0)
print("pattern written", len(notes))
