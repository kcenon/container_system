---
doc_id: "CNT-ARCH-008"
doc_title: "Ecosystem Integration Map"
doc_version: "1.0.0"
doc_date: "2026-12-20"
doc_status: "Released"
project: "container_system"
category: "ARCH"
---

# Ecosystem Integration

## Position in kcenon Ecosystem

- **Tier:** 1 (Core Data & Serialization)
- **Lifecycle Status:** `active`
- **Role:** High-performance C++20 type-safe containers and SIMD-accelerated multi-format serialization (Binary, JSON, XML, MessagePack).

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="./assets/diagrams/ecosystem-self-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="./assets/diagrams/ecosystem-self.svg">
  <img src="./assets/diagrams/ecosystem-self.svg" alt="kcenon 14-repository ecosystem topology highlighting container_system">
</picture>

## Dependencies

| System | Requirement | Purpose |
|--------|-------------|---------|
| [common_system](https://github.com/kcenon/common_system) | Required | `Result<T>` error handling and shared ecosystem interfaces |

## Dependent Systems

| System | Relationship | How It Uses `container_system` |
|--------|--------------|--------------------------------|
| [database_system](https://github.com/kcenon/database_system) | Optional | Serialized container values and record payloads |
| [messaging_system](https://github.com/kcenon/messaging_system) | Required | Structured message payloads and serialization |
| [file_trans_system](https://github.com/kcenon/file_trans_system) | Required | Chunk metadata and transfer protocol containers |
| [pacs_system](https://github.com/kcenon/pacs_system) | Required | DICOM dataset containers and serialization |
| [pacs_bridge](https://github.com/kcenon/pacs_bridge) | Integrated mode | Structured HL7/FHIR and PACS payload containers |
| [dicom_viewer](https://github.com/kcenon/dicom_viewer) | Transitive (`pacs_system`) | DICOM data containers via `pacs_system` |

## All Ecosystem Systems

| Tier | System | Status | Description | Repository |
|------|--------|--------|-------------|------------|
| 0 | common_system | `active` | Foundation interfaces, `Result<T>`, DI, resilience | [Repo](https://github.com/kcenon/common_system) |
| 1 | thread_system | `active` | Thread pools, DAG scheduling, lock-free queues | [Repo](https://github.com/kcenon/thread_system) |
| 1 | **container_system** *(Current)* | `active` | Type-safe containers and serialization | [Repo](https://github.com/kcenon/container_system) |
| 2 | logger_system | `active` | Async logging, pluggable writers, encryption | [Repo](https://github.com/kcenon/logger_system) |
| 3 | monitoring_system | `active` | Metrics, distributed tracing, health monitoring | [Repo](https://github.com/kcenon/monitoring_system) |
| 3 | database_system | `active` | Multi-backend DAL (PostgreSQL, MySQL, SQLite, MongoDB, Redis) | [Repo](https://github.com/kcenon/database_system) |
| 4 | network_system | `active` | Zero-Asio C++20 networking (TCP/TLS, UDP/DTLS, QUIC, HTTP/1-3, WebSocket, gRPC) | [Repo](https://github.com/kcenon/network_system) |
| 5 | messaging_system | `experimental` | Pub/sub, request/reply, event streaming, pipelines | [Repo](https://github.com/kcenon/messaging_system) |
| 5 | file_trans_system | `active` | Chunk-based streaming file transfer with LZ4 & AES-256-GCM | [Repo](https://github.com/kcenon/file_trans_system) |
| 5 | pacs_system | `active` | Native C++20 DICOM PACS (DIMSE, DICOMweb, codecs, IHE) | [Repo](https://github.com/kcenon/pacs_system) |
| 6 | pacs_bridge | `active` | HIS/RIS HL7 v2 / FHIR R4 gateway for PACS | [Repo](https://github.com/kcenon/pacs_bridge) |
| 6 | dicom_viewer | `active` | Headless DICOM server + web viewer (3D/MPR, PACS integration) | [Repo](https://github.com/kcenon/dicom_viewer) |
| Infra | vcpkg-registry | `active` | Public vcpkg custom registry for Core 8 packages | [Repo](https://github.com/kcenon/vcpkg-registry) |
| Infra | dcmtk-docker | `active` | Dockerized DCMTK PACS integration test environment | [Repo](https://github.com/kcenon/dcmtk-docker) |

## Ecosystem Overview

See [ECOSYSTEM_OVERVIEW.md](https://github.com/kcenon/common_system/blob/main/docs/ECOSYSTEM_OVERVIEW.md) for the complete dependency graph, version compatibility matrix, and vcpkg baseline guide.
