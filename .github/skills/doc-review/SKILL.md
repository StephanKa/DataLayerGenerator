---
name: doc-review
description: "Review and improve documentation quality across C++ and Python codebases. Use when the user asks to check, review, or improve documentation, mentions /doc-review, or asks about Doxygen comments, docstrings, or documentation consistency."
license: MIT
---

# Documentation Review

Follow [the shared AI policy](../../instructions/core-policy.instructions.md) for scope, worktree preservation, and reporting.

## Overview

Systematically review the requested documentation and relevant source for correctness, style compliance, consistency with actual behavior, and linguistic quality. Report findings with file paths and line numbers. This skill is review-only; direct drafting or editing requests belong to the Documentation Writer. Apply review findings only after the user explicitly selects or approves them.

## Use And Boundaries

- Use for review of documentation, Doxygen comments, and docstrings against relevant code, project conventions, and verified behavior.
- Do not use as the authoring workflow for a directly requested documentation change; route that work to the Documentation Writer.
- Keep the requested file/scope bounded. Do not apply review findings without explicit approval for those edits.

---

## Review Checklist

### 1. Consistency — Code vs. Documentation

Verify that documentation accurately reflects the actual code:

- **Function / method names**: Documented name matches definition
- **Parameter names**: Every parameter in the signature is documented; no extra parameters documented that do not exist
- **Parameter types**: Documented types match the actual signature types
- **Return type / value**: Documented return description matches actual return type
- **Exceptions / error codes**: Documented `@throws` / `raises` entries match what can actually be thrown or returned
- **Template parameters** (C++): Each `@tparam` matches a template parameter in the definition
- **Overloads and overrides**: Derived-class overrides document any behavioural differences from the base

#### How to check

```bash
# Find all documented symbols and compare with definitions
grep -n "@param\|@return\|@throws\|@tparam" <file>

# List all function signatures for comparison
grep -n "^\s*\(\(virtual\|static\|inline\|explicit\)\s*\)*\w.*(" <cpp_file>
grep -n "^\s*def " <py_file>
```

### 2. Style — C++ with Doxygen

Every public symbol (class, struct, function, method, enum, typedef, global variable) must have a Doxygen block.

#### Required Doxygen block structure

```cpp
/**
 * @brief One-sentence summary ending with a period.
 *
 * Optional longer description providing context, behaviour details,
 * preconditions, postconditions, or usage examples.
 *
 * @tparam T  Description of template parameter T.
 * @param  name  Description of parameter (starts with capital, ends with period).
 * @return Description of the return value (starts with capital, ends with period).
 * @throws std::invalid_argument  When the input is out of range.
 *
 * @note   Optional note.
 * @warning Optional warning.
 * @see    RelatedClass, relatedFunction()
 */
```

#### Style rules

| Rule | Detail |
|------|--------|
| Comment style | `/** … */` for multi-line, `///` for single-line |
| `@brief` | Mandatory on every block; one sentence only |
| Parameter order | Match the function signature order |
| `@param` direction | Use `[in]`, `[out]`, `[in,out]` where direction is non-obvious |
| Descriptions | Start with a capital letter, end with a period |
| No duplication | `@brief` must not repeat the symbol name verbatim |
| Markdown in body | Allowed (`` ` `` for code, `\n` for lists) |
| Private members | At least `/// @brief` or a brief `//!` comment |

#### Common C++ Doxygen anti-patterns to flag

- Missing `@brief`
- `@param` names that do not match the signature
- Copy-pasted descriptions that do not match the actual function
- Documented return on `void` functions
- `@return` missing on non-`void` functions
- `@throws` undocumented for throwing functions

### 3. Style — Python with Docstrings

Every public module, class, function, and method must have a docstring.

#### Preferred style: Google-style docstrings

```python
def function_name(param1: int, param2: str = "default") -> bool:
    """One-sentence summary ending with a period.

    Optional extended description providing context, behaviour,
    preconditions, postconditions, or usage examples.

    Args:
        param1: Description of param1 (starts with capital, ends with period).
        param2: Description of param2. Defaults to "default".

    Returns:
        Description of the return value (starts with a capital, ends with a period).

    Raises:
        ValueError: When param1 is negative.

    Example:
        >>> function_name(1, "hello")
        True
    """
```

#### Also acceptable: NumPy-style (keep consistent within a file)

```python
def function_name(param1, param2="default"):
    """
    One-sentence summary ending with a period.

    Parameters
    ----------
    param1 : int
        Description.
    param2 : str, optional
        Description. Default is "default".

    Returns
    -------
    bool
        Description.
    """
```

#### Style rules

| Rule | Detail |
|------|--------|
| First line | Short summary sentence, ends with period |
| Blank line | Blank line between summary and body (if body present) |
| Sections | `Args`, `Returns`, `Raises`, `Example` (Google) or NumPy sections |
| Private methods | At minimum a one-line docstring |
| Module docstring | At top of file, before imports |
| Consistency | Use one style (Google or NumPy) throughout the entire file |

#### Common Python docstring anti-patterns to flag

- Missing docstring on public function or class
- Docstring that does not list all parameters
- Parameter names that differ from the function signature
- Return documented for functions that return `None`
- `Raises` section missing for functions that raise exceptions

### 4. Grammar and Clarity

Check all documentation text for:

- **Spelling errors**: Common technical mis-spellings (`recieve`, `occured`, `paramter`, etc.)
- **Grammar**: Subject–verb agreement, correct tense (use present tense: "Returns the value", not "Returned the value")
- **Clarity**: Avoid vague words (`thing`, `stuff`, `it`, `data`); use precise nouns
- **Redundancy**: Remove phrases like "This function…", "This method…" at the start of `@brief` / summary lines
- **Completeness**: Every sentence must be a complete thought; avoid trailing "..."
- **Consistency**: Use the same term for the same concept throughout the file (e.g., always "index" not sometimes "index" and sometimes "position")

## Workflow

### Step 1 — Identify files to review

```bash
# Find all C++ source files with potential documentation
find . -name "*.hpp" -o -name "*.h" -o -name "*.cpp" | sort

# Find all Python files
find . -name "*.py" | sort
```

### Step 2 — Run checks per file

For each file:
1. Determine language (C++ or Python)
2. Extract all documented symbols
3. Cross-reference with actual signatures
4. Check style compliance
5. Check grammar and clarity; for Markdown files, add `prose-checker` results when that skill is installed

### Step 3 — Report findings

Group findings by category and severity:

```
## Documentation Review Report

### [CONSISTENCY] src/foo.hpp:42
Function `Bar::compute()` documents parameter `val` but signature has `value`.

### [STYLE] src/foo.hpp:55
Missing @brief on public method `Bar::reset()`.

### [GRAMMAR] src/baz.py:18
`recieve` → `receive` in docstring of `fetch_data()`.
```

Severity levels:
- **ERROR**: Inconsistency between code and docs (misleads users)
- **WARNING**: Missing required documentation element
- **INFO**: Style deviation or grammar issue

### Step 4 — Apply fixes (with confirmation)

Ask the user which findings to fix before modifying any file. Apply fixes incrementally, one file at a time, and show a diff or summary of each change.

## Safety Rules

- **Never change logic** — only documentation text and comment blocks
- **Ask before editing** if the correct fix is ambiguous (e.g., parameter name mismatch: rename the doc or the code?)
- **Preserve existing style** within a file when it is consistent, even if it differs from the preferred style
- Report findings even when not asked to auto-fix

## Output

Return actionable findings grouped by severity, with affected file and line, evidence, and a proposed fix. State the reviewed scope and any checks that were unavailable; do not apply findings without explicit approval.
