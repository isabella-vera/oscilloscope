# microPs Oscilloscope — project website

Static website for our Harvey Mudd College E155 (microPs) final project: a digital oscilloscope built with an STM32L432KC microcontroller and a Lattice iCE40 UP5K FPGA.

By Isabella Vera and Esteban Gonzalez.

## Pages

| File | Page |
| --- | --- |
| `index.html` | Home |
| `mcu.html` | System Design: MCU |
| `fpga.html` | System Design: FPGA (with the testbench carousel) |
| `hardware.html` | System Design: Hardware |
| `results.html` | Results (with the demo video) |

Images are in `assets/img/`. The site is plain HTML, CSS and a little JavaScript, so it needs no build step.

## Hosting on GitHub Pages

1. Put every file and folder from this zip at the **top level** of the repository, including `.nojekyll` and the `assets` folder. `index.html` must sit at the repository root.
2. On GitHub, open the repository's **Settings → Pages**.
3. Under **Build and deployment**, set **Source** to **Deploy from a branch**, choose `main` and `/ (root)`, and click **Save**.
4. After a minute or two the site appears at `https://<your-username>.github.io/<repository-name>/`.
