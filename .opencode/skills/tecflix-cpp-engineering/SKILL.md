---
name: tecflix-cpp-engineering
description: Develop, maintain, test, debug and review Tecflix C++ components while respecting their individual architectures, approved specifications, build systems and dependencies.
---

# Tecflix C++ Engineering

## 1. Purpose

This skill provides technical guidance for developing and maintaining the C++ components of Tecflix.

It helps agents understand existing implementations, validate changes and avoid introducing incompatible dependencies or architectural assumptions.

This skill complements the repository's `AGENTS.md`. It does not replace project-wide instructions, approve architectural decisions or override project specifications.

## 2. Scope

Use this skill when working on C++ code belonging to:

- Users API.
- Metadata API.
- Streaming API.
- Shared C++ components, if their existence and shared responsibility have been established.

The three APIs have different responsibilities and potentially different technical constraints.

Do not assume that they must use the same internal architecture, persistence mechanism, communication library, build system or dependency strategy.

## 3. Source-of-truth hierarchy

Before implementing a change, identify the applicable sources:

1. Official project requirements.
2. `AGENTS.md` and approved project specifications.
3. The specification of the component being modified.
4. Approved architectural decisions and API contracts.
5. Existing implementation and tests.
6. External technical documentation.

Respect the approval status of each document.

If two authoritative sources conflict, document the conflict and request human resolution. Do not select one interpretation unilaterally.

Existing code is evidence of implementation, not automatic approval of its architecture.

## 4. Initial inspection

Before changing C++ code:

1. Identify the active Git branch and working tree state.
2. Locate the component's source files, headers, tests and configuration.
3. Read its applicable specification and documentation.
4. Identify the compiler, language standard and build system actually used.
5. Inspect dependency declarations and existing third-party libraries.
6. Identify how the component is built and tested.
7. Check whether the proposed change affects other components or public interfaces.

Do not assume that CMake, MSVC, GCC, Clang, vcpkg, Conan or any particular testing framework is being used.

Verify the repository before selecting commands or tools.

## 5. Component boundaries

Respect the responsibility of each API.

### Users API

This component manages user-related operations.

The official project requirements describe user registration, updating and querying, with binary file persistence and an on-disk B-tree.

Do not assume that proposed implementation details, additional operations or persistence mechanisms are approved unless documented accordingly.

### Metadata API

This component manages video metadata.

The official project requirements identify MongoDB as its database technology.

Do not assume that a particular database schema, collection structure, indexing strategy, serialization format or HTTP contract is approved without supporting documentation.

### Streaming API

This component handles video streaming and transcoding responsibilities.

The official requirements identify FFmpeg and compatibility with an open-source video player such as Shaka Player or Dash.js.

Inspect the actual implementation before assuming its transport protocol, manifest format, segmentation strategy or transcoding workflow.

### Cross-component integration

Do not introduce shared abstractions merely to make the APIs look uniform.

A shared library or common interface requires a concrete justification and must respect the approved architecture.

## 6. C++ engineering practices

Apply practices appropriate to the existing codebase and language standard.

### General principles

- Prefer clear ownership and explicit resource management.
- Avoid memory leaks, dangling references and undefined behavior.
- Use RAII where appropriate.
- Prefer standard library facilities over custom implementations when they satisfy the requirements.
- Avoid unnecessary raw memory management.
- Keep interfaces explicit and responsibilities cohesive.
- Minimize unnecessary coupling.
- Handle errors explicitly.
- Avoid silent failure and unexplained fallback behavior.

### Object-oriented design

The project requires object-oriented design.

Use encapsulation and clear responsibility boundaries where appropriate.

Do not introduce inheritance, abstract interfaces, templates or complex design patterns without a justified need.

### Resource management

Pay particular attention to:

- File handles.
- Network sockets.
- Database connections.
- Dynamic memory.
- Threads and synchronization.
- External process management.
- Multimedia resources.

Ensure that resource lifetimes are explicit and that cleanup occurs correctly.

### Error handling

- Validate inputs at component boundaries.
- Distinguish expected operational errors from programming errors.
- Preserve useful diagnostic information.
- Avoid catching exceptions only to discard them.
- Do not report an operation as successful when it has failed.

### Concurrency

When modifying concurrent code:

- Identify shared mutable state.
- Inspect existing synchronization mechanisms.
- Avoid data races and deadlocks.
- Consider resource contention.
- Validate thread and object lifetimes.

Do not introduce concurrency simply to improve apparent performance.

## 7. Dependencies and external libraries

Before adding a dependency:

1. Determine whether the functionality already exists in the project.
2. Check whether an existing dependency provides it.
3. Verify compatibility with the current compiler and build system.
4. Evaluate maintenance, portability and integration costs.
5. Explain why the dependency is necessary.

Do not install packages, modify global environments or change dependency managers without authorization.

Do not replace an existing library simply because another option is more familiar.

Use Context7 or official documentation when external technical documentation is necessary. Verify that the documentation corresponds to the actual library and version in use.

## 8. Build and validation workflow

Before implementation, establish the current validation baseline whenever practical.

Identify the real commands used by the component.

After implementation, validate in this order:

1. Compile the affected component.
2. Run the relevant unit tests.
3. Run integration tests when available and applicable.
4. Run static analysis or formatting checks if configured.
5. Validate dependent components when interfaces have changed.
6. Inspect compiler warnings and runtime diagnostics.
7. Review the final diff.

Do not invent successful test results.

If a test cannot run because of an environmental limitation, report that limitation explicitly.

Distinguish:
- Pre-existing failures.
- Failures introduced by the change.
- Failures caused by unavailable dependencies or infrastructure.
- Tests that were not executed.

Do not modify unrelated files merely to make validation pass.

## 9. API and interface changes

Before modifying an API contract:

- Locate its approved specification.
- Identify existing consumers.
- Determine whether the change is backward-compatible.
- Inspect serialization and error-response conventions.
- Identify required updates to integration tests and documentation.

Do not invent endpoints, fields, status codes, authentication mechanisms or serialization conventions.

If the contract is missing, incomplete or awaiting approval, request clarification before implementing assumptions that would affect other components.

## 10. Performance and reliability

Optimize based on evidence.

When investigating performance:

1. Identify the operation being measured.
2. Establish a baseline.
3. Collect relevant measurements.
4. Locate the bottleneck.
5. Propose a targeted change.
6. Measure again.
7. Check whether the change introduces regressions.

Do not introduce caching, parallelism, custom data structures or complex algorithms without a justified requirement.

For file persistence, networking and multimedia processing, consider failure recovery, resource limits and partial operations.

## 11. Code review

Before considering a change complete, inspect:

- Correctness.
- Ownership and resource lifetime.
- Error handling.
- Boundary conditions.
- Thread safety, when applicable.
- Dependency changes.
- Public interface changes.
- Tests.
- Unintended modifications.

Report important findings with file references and an explanation of their impact.

Do not conceal limitations or unresolved issues.

## 12. Restrictions

- Follow `AGENTS.md` and its authorization boundaries.
- Do not create commits, push changes or alter branches without authorization.
- Do not overwrite existing work without inspection.
- Do not introduce a global architectural pattern based on one API's implementation.
- Do not treat pending proposals as approved decisions.
- Do not modify unrelated components.
- Do not write, edit, translate or generate content intended for the restricted V2.0 academic paper.

Technical implementation and testing assistance remain permitted when they do not produce content for that paper.

## 13. Expected working method

For substantial tasks, follow this sequence:

1. Understand the request.
2. Inspect the component and its specifications.
3. Identify constraints and dependencies.
4. Establish the validation baseline.
5. Propose an implementation approach.
6. Implement only the authorized scope.
7. Validate the result.
8. Review the diff.
9. Report changes, evidence, limitations and outstanding decisions.

The objective is not merely to produce compiling C++ code. It is to produce code that respects the component's requirements, interfaces and engineering constraints.
