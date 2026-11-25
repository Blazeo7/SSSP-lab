# Rules

## Commits

- Split work into logical commits, one concern per commit (e.g. build change, domain change, new service, API layer, docs). Never bundle a whole task into one commit.
- Order commits so that each one builds and passes the tests on its own.
- Each commit's tests go in the same commit as the code they test.
- Messages follow [Conventional Commits](https://www.conventionalcommits.org): `<type>: <subject>`.
  - The subject is terse: lowercase and imperative, with no trailing period. The whole line is ≤ 50 characters, e.g. `feat: add graph generator`.
  - Types:
    - `feat`: new functionality
    - `fix`: bug fix
    - `refactor`: code change with no behaviour change
    - `perf`: performance improvement
    - `test`: tests only
    - `docs`: documentation
    - `build`: CMake or dependencies
    - `chore`: anything else
  - Add a body only when the reason for the change isn't obvious from the subject.
- Commit finished work without waiting to be asked. Don't push unless asked.

## Branches

- Every new feature gets its own branch off `main`, named `feat/<short-name>` (e.g. `feat/custom-binary-heap`). Create it before the first commit.
- Merge into `main` only when asked.
