# Modernization Requirements

## Scope

- System: DataLayerGenerator development and delivery workflows.
- Sources: Project owner decisions in the modernization discussion and the existing repository.
- Status: All statements are proposed, not approved. They describe the requested direction, not verified implementation.
- Allocation: The project owner accepted the process-level Build and Packaging, CI, Development Environment, and AI Workflows subsystem names for this draft. This is not an approved product architecture.
- Coverage: This initial draft records selected decisions. Remaining acceptance details must be resolved before review or implementation approval.

## Features and Options

The project owner classified these capabilities as mandatory. Individual
workflow execution may still be opt-in.

| Feature ID | Feature | Selection | Parent stakeholder IDs | Description |
| --- | --- | --- | --- | --- |
| `FEAT-BUILD` | Build and packaging | Mandatory | [STK-001](#stk-001) | CMake and Conan workflow. |
| `FEAT-CI` | Continuous integration | Mandatory | [STK-001](#stk-001) | GitHub Actions validation. |
| `FEAT-ENV` | Development environment | Mandatory | [STK-001](#stk-001) | Docker and dev-container support. |
| `FEAT-AI` | AI workflows | Mandatory | [STK-001](#stk-001) | Adapted agent and skill workflows. |

## Stakeholder Requirements

<a id="stk-001"></a>
### STK-001 - Maintain modern development workflows

- Statement: The project shall provide maintainers with development and verification workflows for the DataLayerGenerator project.
- Pattern: Ubiquitous
- Parent: None
- Feature/Option: Shared modernization scope.
- Verification: Inspection of the approved workflow documentation and verification results.
- Status: Proposed
- Rationale: The project owner requested modernization of build, CI, environment, and AI workflows.

## System Requirements

<a id="sys-001"></a>
### SYS-001 - Require the selected CMake minimum

- Statement: The project build shall require CMake version 4.3 or later.
- Pattern: Ubiquitous
- Parent: [STK-001](#stk-001)
- Feature/Option: `FEAT-BUILD` (Mandatory).
- Allocated to: Build and Packaging.
- Verification: Inspect the documented and configured minimum and verify configuration with supported and unsupported CMake versions.
- Status: Proposed
- Rationale: The project owner explicitly selected CMake 4.3 as the new minimum.

<a id="sys-002"></a>
### SYS-002 - Compile the ARM configurations in CI

- Statement: The GitHub Actions workflow shall compile the ARM Cortex-M4 debug and release configurations.
- Pattern: Ubiquitous
- Parent: [STK-001](#stk-001)
- Feature/Option: `FEAT-CI` (Mandatory).
- Allocated to: CI.
- Verification: Inspect the workflow and successful job logs for both configurations.
- Status: Proposed
- Rationale: The project owner accepted an ARM compile-only CI matrix.

<a id="sys-003"></a>
### SYS-003 - Provide a development container

- Statement: The project shall provide a VS Code development container for its development workflow.
- Pattern: Ubiquitous
- Parent: [STK-001](#stk-001)
- Feature/Option: `FEAT-ENV` (Mandatory).
- Allocated to: Development Environment.
- Verification: Inspect the container configuration and demonstrate that its image can be built.
- Status: Proposed
- Rationale: The project owner requested development-container support.

<a id="sys-004"></a>
### SYS-004 - Provide an opt-in requirements review

- Statement: When a user explicitly requests the sequential requirements-review workflow, the project shall provide a workflow for Requirements Engineer, Architect, Tester, and user approval in that order.
- Pattern: Event-driven
- Parent: [STK-001](#stk-001)
- Feature/Option: `FEAT-AI` (Mandatory).
- Allocated to: AI Workflows.
- Verification: Inspect the workflow and exercise its ordering and approval checks.
- Status: Proposed
- Rationale: The project owner selected the opt-in requirements-review workflow.

## Subsystem Requirements

<a id="sub-build-001"></a>
### SUB-BUILD-001 - Set the CMake minimum

- Statement: The root CMake configuration shall declare CMake version 4.3 as its minimum.
- Pattern: Ubiquitous
- Parent: [SYS-001](#sys-001)
- Feature/Option: `FEAT-BUILD` (Mandatory).
- Allocated to: Build and Packaging.
- Verification: Inspect the root CMake configuration.
- Status: Proposed
- Rationale: This allocates the selected minimum to the root build configuration.

<a id="sub-ci-001"></a>
### SUB-CI-001 - Run ARM build jobs

- Statement: The CI subsystem shall run a build for each of the ARM Cortex-M4 debug and release configurations.
- Pattern: Ubiquitous
- Parent: [SYS-002](#sys-002)
- Feature/Option: `FEAT-CI` (Mandatory).
- Allocated to: CI.
- Verification: Inspect the CI job definitions and execution logs.
- Status: Proposed
- Rationale: The accepted matrix requires both ARM configurations.

<a id="sub-env-001"></a>
### SUB-ENV-001 - Configure the development container

- Statement: The Development Environment subsystem shall provide the configuration needed to build the VS Code development container.
- Pattern: Ubiquitous
- Parent: [SYS-003](#sys-003)
- Feature/Option: `FEAT-ENV` (Mandatory).
- Allocated to: Development Environment.
- Verification: Inspect the configuration and demonstrate the container build.
- Status: Proposed
- Rationale: The container requires a buildable configuration.

<a id="sub-ai-001"></a>
### SUB-AI-001 - Gate requirements review

- Statement: When a user explicitly requests sequential requirements review, the AI Workflows subsystem shall require the Requirements Engineer, Architect, Tester, and user approval stages in that order.
- Pattern: Event-driven
- Parent: [SYS-004](#sys-004)
- Feature/Option: `FEAT-AI` (Mandatory).
- Allocated to: AI Workflows.
- Verification: Exercise the workflow record validator with valid and out-of-order stage records.
- Status: Proposed
- Rationale: The requested workflow uses sequential reviews and explicit user approval.

## Traceability

### System-to-Subsystem Requirements Overview

| System Requirement | Subsystem Requirements |
| --- | --- |
| [SYS-001](#sys-001) | [SUB-BUILD-001](#sub-build-001) |
| [SYS-002](#sys-002) | [SUB-CI-001](#sub-ci-001) |
| [SYS-003](#sys-003) | [SUB-ENV-001](#sub-env-001) |
| [SYS-004](#sys-004) | [SUB-AI-001](#sub-ai-001) |

### Parent-Child Traceability

| Parent ID | Child IDs | Coverage or allocation note |
| --- | --- | --- |
| [STK-001](#stk-001) | [SYS-001](#sys-001), [SYS-002](#sys-002), [SYS-003](#sys-003), [SYS-004](#sys-004) | Initial subset; see open questions. |
| [SYS-001](#sys-001) | [SUB-BUILD-001](#sub-build-001) | Build and Packaging. |
| [SYS-002](#sys-002) | [SUB-CI-001](#sub-ci-001) | CI. |
| [SYS-003](#sys-003) | [SUB-ENV-001](#sub-env-001) | Development Environment. |
| [SYS-004](#sys-004) | [SUB-AI-001](#sub-ai-001) | AI Workflows. |

### System Verification Traceability

| System Requirement | Subsystem Requirements | Related Tests |
| --- | --- | --- |
| [SYS-001](#sys-001) | [SUB-BUILD-001](#sub-build-001) | No related tests; verification by inspection and configuration. |
| [SYS-002](#sys-002) | [SUB-CI-001](#sub-ci-001) | No related tests; verification by inspection and CI execution. |
| [SYS-003](#sys-003) | [SUB-ENV-001](#sub-env-001) | No related tests; verification by inspection and demonstration. |
| [SYS-004](#sys-004) | [SUB-AI-001](#sub-ai-001) | No related tests; verification by inspection and workflow demonstration. |

## Open Questions

| Question ID | Question / TBD | Affected requirement IDs | Owner | Resolution |
| --- | --- | --- | --- | --- |
| `TBD-001` | Which features are mandatory and which are optional, and what are their selection boundaries? | [SYS-001](#sys-001), [SYS-002](#sys-002), [SYS-003](#sys-003), [SYS-004](#sys-004) | Project owner | Resolved: all four capabilities are mandatory. |
| `TBD-002` | Where should the Conan package and separate consumer verification be enforced, and what detailed consumer behavior must be covered? | [STK-001](#stk-001) | Project owner | Resolved: run in CI; the separate consumer finds the package, generates a small model, and builds it. |
| `TBD-003` | Which maintenance exception categories, canonical records, and adoption baseline will apply to strict commit traceability? | [STK-001](#stk-001) | Project owner | Open |

## Selected Acceptance Criteria

These selections remain proposed requirements pending the complete review and approval process:

- Host CI: Windows and Linux debug and release builds and tests must succeed; ARM debug and release builds must succeed.
- Conan: CI must build the package and a separate consumer that finds the package and generates and builds a small model.
- Docker: The configured images must build; opening the development container is not required for acceptance.
- Static analysis: Analysis findings are advisory and do not block CI.
- Commit traceability: Strict enforcement remains disabled until its baseline, canonical records, and maintenance exceptions are agreed.
