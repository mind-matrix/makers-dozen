# Anny export

`export_anny.py` writes the arrays of Anny's default model to `data/anny/anny.mdanny` and reference bodies to
`tools/Character/test/data/anny_golden.mdanny`. It runs once per Anny release; application builds never run Python.

Requirements: Python 3.10 or later with `anny==0.6.2`, `torch` and `numpy`.

```
python export_anny.py --model ../../data/anny/anny.mdanny \
    --golden ../../tools/Character/test/data/anny_golden.mdanny
```

The script refuses Anny configurations the C++ evaluator does not implement: bone orientations other than `cached`,
a rest orientation refiner, local changes or facial actions.
