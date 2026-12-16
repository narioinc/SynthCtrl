import React from 'react';
import Link from '@docusaurus/Link';
import useBaseUrl from '@docusaurus/useBaseUrl';
import Layout from '@theme/Layout';

const FEATURES = [
  {
    title: 'Zero Desktop Software',
    desc: 'Embedded JavaScript UI hosted directly on the ESP32-C6. Open SynthCtrl on any phone, tablet, or laptop browser over Wi-Fi.',
  },
  {
    title: 'Tight 480 PPQN Timing on P4',
    desc: 'Core 1 on the ESP32-P4 is dedicated exclusively to real-time MIDI sequencing with zero heap allocations and lock-free USB Host output.',
  },
  {
    title: 'Piano Roll + 8×8 Pad Matrix',
    desc: 'Seamlessly switch any of the 8 tracks between a polyphonic Piano Roll for chords/melodies and an 8×8 Pad Matrix for drums and samples.',
  },
  {
    title: '8 Tracks · 8 MIDI Preset Slots',
    desc: 'Dedicated sequencer per MIDI channel (1–8), with built-in M-VAVE FM-1 Sloop & Jiant presets plus 6 customizable user preset slots.',
  },
  {
    title: 'Onboard SDIO Interconnect',
    desc: 'Targets the Waveshare ESP32-P4-WIFI6-DEV-KIT using its hardwired 4-bit SDIO bus between P4 and C6—no external jumper wires required.',
  },
  {
    title: 'In-UI GitHub Releases OTA',
    desc: 'Flash both chips independently over dual USB, then update both ESP32-P4 and ESP32-C6 directly from GitHub Releases inside the Web UI.',
  },
];

export default function Home(): React.JSX.Element {
  const posterUrl = useBaseUrl('/img/synthctrl-poster.svg');
  return (
    <Layout
      title="SynthCtrl — Dual-MCU USB MIDI Synth Sequencer"
      description="Standalone ESP32-P4 + ESP32-C6 USB MIDI sequencer with embedded Piano Roll & 8x8 Pad UI for M-VAVE FM-1 (Sloop, Jiant) and 8-track synths."
    >
      <main>
        <div className="hero-poster-wrap">
          <img src={posterUrl} alt="SynthCtrl Poster" />
          <div style={{display: 'flex', gap: '1rem', justifyContent: 'center', marginTop: '1.75rem', flexWrap: 'wrap'}}>
            <Link className="button button--primary button--lg" to="/docs/intro">
              Read the Docs
            </Link>
            <Link className="button button--secondary button--lg" to="/docs/flashing">
              Dual-USB Flashing Guide
            </Link>
            <Link
              className="button button--outline button--info button--lg"
              href="https://github.com/narioinc/SynthCtrl/releases"
            >
              Latest Releases
            </Link>
          </div>
        </div>

        <section className="feature-grid">
          {FEATURES.map((f) => (
            <div key={f.title} className="feature-card">
              <h3>{f.title}</h3>
              <p style={{marginBottom: 0}}>{f.desc}</p>
            </div>
          ))}
        </section>
      </main>
    </Layout>
  );
}
