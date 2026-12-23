# Candidate 1 design review

[Decision report and three first readings](MKS-70-Candidate-1-Review.pdf) · [Customer brief](Original-review-brief.pdf)

Three AI personas reviewed the same three rendered pages independently, without the earlier chat, source files or each other’s opinions. These are design critiques. They cannot establish demand, tactile comfort or musical results. The studio player and reviewer both approached the product as keyboard performers, so the overlap deserves less weight than independent user testing. The starting Patch pictured in the brief also influenced the scenarios.

## Full reports

- [Bedroom enthusiast](bedroom.md)
- [Session keyboard player](studio.md)
- [Music equipment reviewer](reviewer.md)

Each contains the initial reading and both follow-up responses. The first invitation asked each reader to assess a musical task, layout, capabilities, risks, priorities, tradeoffs and a buying or editorial verdict. In [round one](proposal.md) each saw the [trial screens](trial.png) and the same choices. In [round two](revision.md) each saw the [revised sequence](revision.png). Their agreement on the proposed solutions followed a prompted comparison. No new hardware or firmware changes were authorised by this review.

## Basis for the recommendations

The following project links work in the repository. The host test uses the current checkout and synthetic feedback. Run it from the repository root with the command below.

- [Controller design](../../docs/03-mks-70-controller-spec.md) and [encoder workflow](../../docs/22-single-encoder-workflow.md) define the two recall paths, target behaviour, SHIFT, MANUAL and DATA. The full-panel menu differs from the breadboard navigation build.
- [Display guide](../../docs/16-controller-design-style.md) and [navigation implementation](../../firmware/pico2/navigation.cpp) cover the named default, actual menu messages and timing. New screens are proposals using the existing [drawing routines](../../firmware/pico2/menu_display.hpp). They were checked as 128 × 64 renders. The review screen trades the tall Tone name for an explicit destination and ongoing edit target. Compare the smaller name on hardware before adopting it.
- [Bench write results](../../docs/19-controller-write.md) and [recovery limits](../../docs/17-pico-resync.md) separate verified single Tone storage from full Patch recall. Prior trials on Vecoven 3.24 do not establish behaviour across every 3.x configuration. A rack-save demonstration is a proposed acceptance test. A session sheet would help document settings but cannot restore unsaved edits.
- [Panel centres](../candidate-1/MKS-70-Candidate-1-Centres.csv) supply distances. Each nominal edge gap equals centre distance minus both radii. No tactile test took place.
- [Controller engine](../../src/controller.cpp) and [host check](sweep-check.cpp) reproduce the actual return from a linked sweep. The proposed alternative is calculated in the report. It has not been implemented.

```sh
clang++ -std=c++17 -Isrc output/candidate-1-review/sweep-check.cpp src/controller.cpp src/vecoven.cpp -o /tmp/mks70-sweep-check
/tmp/mks70-sweep-check
```

The output should read 40/110, 50/120, 70/127, 40/97 at positions 50, 60, 80 and 50. No device connection is required.
