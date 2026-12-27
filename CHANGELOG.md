# Changelog

Notable changes to this repository, newest first.

## Unreleased

- Add the proprietary license notice, contributing guide, security policy and this changelog.

## 2026-12-27

- Standardise README and add getting started guide and system diagram

## 2026-12-25

- feat: add portable IPC benchmark server and method plugins

## 2026-12-24

- docs: add architecture, protocol and KV260 bring-up guides
- fix(r5): make the I/O task period update safe and accurate
- fix(r5): capture SPSR in the persistent fault record
- fix(r5): initialise and enable the Xilinx exception layer
- fix(r5): export get_resource_table and stop double init/cleanup
- fix(build): use VERSION and ZION_RPU_BUILD_ID in the host simulator
- fix(scripts): default schema sync to the master branch
- fix(engine): process Goodbye without transiently entering Up

## 2026-12-23

- Write the company name as SOCCENTRIC
- Switch license from MIT to AGPL-3.0, with a production license option

## 2026-12-04

- build: no-sudo setup; .basecamp.yml runs make only
- ci: add Docker Compose where the build needs it [skip ci]
- ci: install docker-buildx for BuildKit builds [skip ci]
- ci: set up Basecamp pipeline for a clean runner [skip ci]

## 2026-12-03

- Remove .github folder [skip ci]
- Add Basecamp pipeline [skip ci]

## 2026-12-02

- build: make the Docker build the default make target
- build: ensure Docker image is built before app build

## 2026-12-01

- Initial public release of Zion-RPU
