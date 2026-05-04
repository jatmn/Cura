## Code review loop

After every 3 completed porting tasks, you must perform a code review before continuing.

A porting task means one source file, module, endpoint, class, command, or test suite marked complete in checklists.md.

### Review process

1. Review the recently ported code for:
   - behavior mismatches from the original source
   - missing edge cases
   - compile errors
   - test failures
   - weak error handling
   - incomplete implementations
   - placeholder code
   - duplicated logic
   - security issues
   - bad assumptions
   - inconsistent style

2. Write findings into CODE_REVIEW_FINDINGS.md.

3. Fix every required finding.

4. Run the relevant tests/build.

5. Review the fixes again.

6. If new findings are found, repeat:
   - document finding
   - fix finding
   - test
   - review again

7. Continue this loop until there are no required findings left.

8. Only after the review loop is clean may you continue to the next porting task.

### Rules

- Do not leave required findings unresolved.
- Do not downgrade required findings into optional cleanup unless they are truly not needed for correctness.
- Do not continue porting new files while required review findings are still open.
- Do not stop after writing findings.
- Do not ask the user whether to fix findings.
- Fix them immediately.
- If a finding cannot be fixed, write the exact blocker in CODE_REVIEW_FINDINGS.md and continue fixing any other findings.