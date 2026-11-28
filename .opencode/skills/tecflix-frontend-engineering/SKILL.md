---
name: tecflix-frontend-engineering
description: Develop, maintain, test and review the Tecflix React and TypeScript frontend using its existing Vite, ESLint, CSS and application conventions, while respecting approved API contracts.
---

# Tecflix Frontend Engineering

## 1. Purpose

This skill guides the development and maintenance of the Tecflix web application.

It establishes technical conventions for React, TypeScript, Vite, CSS, application state, API communication, accessibility and validation.

It complements the repository's `AGENTS.md` and the approved specifications.

It does not define or approve the application's overall architecture or API contracts.

## 2. Verified technical baseline

The frontend inspected in `origin/feature/persona1-completa` uses the following resolved versions:

| Technology | Version |
|---|---:|
| React | 19.3.1 |
| React DOM | 19.3.1 |
| TypeScript | 6.0.3 |
| Vite | 8.3.6 |
| @vitejs/plugin-react | 6.2.1 |
| ESLint | 10.14.0 |
| typescript-eslint | 8.72.1 |
| eslint-plugin-react-hooks | 7.1.1 |
| eslint-plugin-react-refresh | 0.5.7 |

The corresponding `package-lock.json` uses lockfile version 3.

These versions describe the inspected branch, not an unconditional guarantee that every branch or future version of the application uses the same configuration.

Before making changes, inspect the active branch's actual `package.json`, `package-lock.json`, TypeScript configuration, Vite configuration and ESLint configuration.

Do not silently upgrade, downgrade or replace dependencies.

## 3. Source-of-truth hierarchy

Before implementing frontend functionality, identify the applicable sources:

1. Official project requirements.
2. `AGENTS.md` and approved project specifications.
3. Approved frontend specifications.
4. Approved API contracts and architectural decisions.
5. Existing implementation and tests.
6. Official technical documentation.

Respect each document's approval status.

If two authoritative sources conflict, document the conflict and request human resolution.

Existing UI behavior does not automatically establish an approved functional or architectural decision.

## 4. Initial inspection

Before modifying the frontend:

1. Identify the active Git branch and working tree state.
2. Locate the actual frontend directory.
3. Inspect `package.json` and `package-lock.json`.
4. Inspect `tsconfig.json` and `tsconfig.app.json`.
5. Inspect `vite.config.ts`.
6. Inspect `eslint.config.js`.
7. Inspect global styles and component styles.
8. Inspect the relevant React components and existing tests.
9. Identify existing API clients and approved contracts.
10. Determine the available validation scripts.

Do not assume that the frontend directory is always named `tecflix-web`.

Do not assume that the current branch contains the same implementation as `origin/feature/persona1-completa`.

## 5. TypeScript conventions

Respect the active TypeScript configuration.

The inspected frontend configuration includes:

- Target: ES2023.
- JSX: react-jsx.
- Module resolution: bundler.
- No emitted JavaScript files.
- Unused locals and parameters are checked.
- Fallthrough cases in switch statements are checked.
- Application configuration includes `src`.

The inspected configuration does not explicitly declare `"strict": true`.

Therefore:

- Do not assume full strict mode is enabled.
- Do not change compiler settings simply to enforce personal preferences.
- Do not weaken existing compiler checks to bypass errors.
- Prefer explicit types for public component interfaces and application data.
- Avoid unnecessary `any`.
- Use `unknown` when the input type is genuinely unknown and narrow it safely.
- Model optional and nullable values explicitly.
- Validate external data before treating it as trusted application data.

When changing TypeScript configuration, explain the impact and request authorization if the change exceeds the task's scope.

## 6. React conventions

Use React components with clear responsibilities.

### Components

- Prefer small, cohesive components.
- Separate presentation from complex application logic when justified.
- Use props to communicate explicit dependencies.
- Avoid unnecessary component abstractions.
- Avoid duplicating substantial UI logic.
- Keep component responsibilities understandable.

Do not impose a folder structure or component architecture that has not been justified by the existing application.

### State

Use React state for values that affect rendering.

Before introducing a new state-management library, evaluate whether React's existing state mechanisms are sufficient.

Do not introduce Redux, Zustand or another state-management dependency without an approved justification.

Avoid duplicated state when a value can be derived from existing state.

### Hooks

Follow the Rules of Hooks.

- Call Hooks at the top level of React components or custom Hooks.
- Do not call Hooks conditionally or inside loops.
- Use `useEffect` for synchronization with external systems.
- Do not use Effects unnecessarily for values that can be calculated during rendering.
- Define correct dependency lists.
- Clean up subscriptions, timers and external resources when necessary.
- Avoid suppressing React Hooks lint warnings without understanding the underlying issue.

Use custom Hooks when they meaningfully encapsulate reusable stateful behavior.

### Effects and asynchronous operations

When using Effects for network requests or subscriptions:

- Handle loading, success and failure states.
- Consider stale responses and component lifecycle.
- Clean up resources where necessary.
- Avoid updating state from obsolete asynchronous operations.
- Do not assume that an Effect runs exactly once in development.

The inspected entry point uses React StrictMode. Account for its development behavior when diagnosing repeated Effects.

Consult current React documentation when behavior is version-sensitive.

## 7. Styling and CSS

The inspected application uses regular CSS files.

The inspected styles include:

- CSS custom properties.
- CSS nesting.
- Flexbox.
- Responsive media queries.
- Hover and focus-visible states.
- Global typography and layout rules.

Preserve existing styling conventions unless there is a justified reason to evolve them.

### Restrictions

Do not introduce the following technologies merely as personal preferences:

- Tailwind CSS.
- Bootstrap.
- CSS Modules.
- Sass.
- Styled Components.
- Another CSS-in-JS library.

A new styling technology requires an explicit justification and authorization.

### CSS practices

- Prefer reusable and understandable class names.
- Avoid unnecessary global selectors.
- Avoid coupling component styles to unrelated DOM structures.
- Use existing design tokens where appropriate.
- Keep responsive behavior intentional.
- Avoid arbitrary fixed dimensions when they compromise adaptability.
- Preserve keyboard-visible focus indicators.
- Consider contrast and readability.

The inspected `App.css` contains selectors from the initial Vite template, including `.counter`, `.hero`, `#center`, `#next-steps` and related decorative elements.

These selectors are not mandatory Tecflix conventions.

Do not preserve unused template styles indefinitely, but inspect their actual usage before removing them.

## 8. Accessibility and interaction

Accessibility is part of the implementation, not a later decoration.

When developing UI:

- Use semantic HTML elements.
- Associate form labels with their controls.
- Provide meaningful button names.
- Preserve keyboard navigation.
- Make focus visible.
- Provide accessible feedback for validation and errors.
- Use appropriate alternative text for meaningful images.
- Avoid relying exclusively on color to communicate state.
- Consider responsive layouts and different viewport sizes.

Do not replace semantic elements with generic containers without a reason.

## 9. API integration

The frontend must integrate with the Tecflix services through approved interfaces.

The official project requirements identify:

- Users API.
- Metadata API.
- Streaming API.

Do not invent their endpoints, request bodies, authentication mechanisms, response schemas, error formats or pagination parameters.

Before integrating a service:

1. Locate its approved specification.
2. Inspect the actual implementation when appropriate.
3. Verify the contract and expected data types.
4. Identify error and loading behavior.
5. Determine whether the contract is stable and approved.
6. Implement only the agreed integration.

If the contract is incomplete or pending approval, request clarification rather than inventing an interface.

### Users API

The frontend must respect the approved registration and authentication contract.

Do not treat local form validation as actual authentication.

Do not store credentials or authentication tokens using an invented mechanism.

### Metadata API

The frontend must respect the approved contract for:

- Video metadata.
- Catalog queries.
- Sorting.
- Pagination.
- Video management.

Do not assume that filtering, sorting or pagination should be performed in the browser when the approved design assigns those operations to the API.

### Streaming API

The official requirements identify Shaka Player or Dash.js as possible open-source playback solutions.

Do not introduce both without a justified decision.

Verify the actual streaming contract, manifest format, media configuration and player integration before implementing playback.

Do not invent streaming URLs or manifest structures.

## 10. Data handling

Treat API responses and external JSON as untrusted input.

- Validate and normalize data at application boundaries.
- Avoid assuming that every response has the expected structure.
- Handle missing and malformed values.
- Distinguish loading, empty, error and success states.
- Avoid silently converting invalid values into plausible data.

Do not confuse local prototype data with persistent backend data.

An operation that only modifies React state must not be described as a persisted operation.

## 11. Dependencies and tooling

Before adding dependencies:

1. Check whether the required functionality already exists.
2. Evaluate native browser and React capabilities.
3. Inspect the existing dependency tree.
4. Verify compatibility with the installed versions.
5. Explain the benefits and maintenance costs.

Do not install packages or update the lockfile without authorization.

Do not introduce another bundler or replace Vite.

Use the existing ESLint configuration rather than replacing it with a different recommended configuration.

The README's suggested ESLint enhancements are not automatically adopted project configuration.

## 12. Validation workflow

Inspect the actual scripts in `package.json` before running commands.

The inspected frontend declares:

- `npm run dev`
- `npm run build`
- `npm run lint`
- `npm run preview`

For code changes, use the relevant validation commands.

The existing build script runs TypeScript project compilation followed by Vite production build.

Recommended validation sequence:

1. Run the relevant lint checks.
2. Run the production build.
3. Execute available tests.
4. Perform functional verification when applicable.
5. Inspect the final diff.

Do not claim that functionality works merely because the build succeeds.

Distinguish compilation, linting, automated tests and actual browser behavior.

Do not invent tests or report tests that were not executed.

## 13. Performance

Avoid premature optimization.

When performance is relevant:

- Identify the actual bottleneck.
- Measure before changing the implementation.
- Avoid unnecessary re-renders.
- Avoid expensive calculations during repeated rendering when evidence justifies optimization.
- Use memoization only when it provides a measurable or clearly justified benefit.
- Consider media loading and playback behavior.
- Avoid introducing caching or state-management infrastructure without justification.

Do not add optimization complexity without evidence.

## 14. Review requirements

Before considering a frontend change complete, inspect:

- Correctness.
- Type safety.
- React Hooks usage.
- Accessibility.
- Responsive behavior.
- Error and loading states.
- API contract compliance.
- Dependency changes.
- Unused code.
- CSS regressions.
- Build and lint results.
- Unintended changes outside the requested scope.

Report important findings and unresolved limitations.

## 15. Restrictions

- Follow `AGENTS.md` and its authorization boundaries.
- Do not modify unrelated components.
- Do not invent or approve API contracts.
- Do not introduce technologies without justification and authorization.
- Do not upgrade or replace dependencies silently.
- Do not overwrite existing work without inspection.
- Do not create commits, push changes or alter branches without authorization.
- Do not treat prototype behavior as completed backend integration.
- Do not write, edit, translate or generate content intended for the restricted V2.0 academic paper.

Technical implementation and testing assistance remain permitted when they do not produce content for that paper.

## 16. Expected working method

For substantial frontend tasks:

1. Understand the requested behavior.
2. Inspect the current branch and implementation.
3. Read the applicable specifications and API contracts.
4. Identify technical constraints.
5. Establish the validation baseline.
6. Propose the smallest justified implementation.
7. Implement only the authorized scope.
8. Run the appropriate validations.
9. Review the final diff.
10. Report changes, evidence, limitations and pending decisions.

The objective is to evolve the Tecflix frontend into a maintainable and integrated application without imposing unapproved architecture or sacrificing the existing project's consistency.
