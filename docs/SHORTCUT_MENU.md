# Shortcut Menu — experimental development

Target: M1 Arc 1.1.1 (not a release yet). No manifest or REDscript changes.

## First stage

- Enable the experimental feature from the Shortcut Menu sidebar page.
- Link existing controls using their Phosphor link button. Inline actions have a separate link.
- Eight fixed positions, clockwise from the top. Existing links open the management page; a ninth link opens it with a pending assignment.
- Reorder, remove, or explicitly replace a position. Numeric and choice controls capture their current value when linked.
- Persistence uses an optional shortcutMenu object in the existing transactional settings store; profiles and mod definitions are unchanged.
- Missing or changed targets remain visible in their original positions. Existing dependency rules apply.
- Hover over the angular radial preview to inspect its live state. Preview never executes an action.

## Next stage (not implemented)

Native hold-to-open and release-to-execute, input ownership and cancellation, atomic revalidation and action dispatch, activation key capture, localization, diagnostics and in-game tests. No game speed or controller hooks in the initial scope.

Technical reference: [ModActivator](https://github.com/Alzucard/ModActivator), particularly its ImGui radial geometry and directional selection. MIT-0. The M1 Arc implementation uses its own angular geometry, theme, registry and input architecture; no external dependency.

## Release gate

Verify Windows CI, first-run and emergency recovery, focus loss and loading, input conflicts, missing mods, schema refresh, both themes, and upgrade from 1.1.0 before merging the gameplay implementation or tagging a release.
