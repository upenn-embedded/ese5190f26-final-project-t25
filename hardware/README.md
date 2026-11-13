# Hardware design files

- `electronics/fsr/frontend.png`: the four-channel FSR front-end diagram, formerly duplicated in `images/` and `sprint1/`.
- `mechanical/enclosure_v2/`: the enclosure design originally under `sprint1/CAD/enclosure_V2/`. The internal folder structure is preserved, including `CAD/` scripts, STEP/STL models, manifests, and review PDFs.

The FSR diagram is a design, not measured sensor validation. See the root README for delivery status and planned tests.

Mechanical scripts resolve their inputs relative to their own location. `CAD/build_cad.py` regenerates files in that directory and requires the packages in `CAD/requirements.txt`. `CAD/independent_export_check.py` reads the exported geometry. Existing JSON reports and PDFs are historical outputs; moving files does not revalidate or regenerate them.

Keep CAD versions together with their input models and scripts. Put new electronics design sources under `electronics/<subsystem>/`; keep test logs and sprint presentation images in the relevant sprint directory.
