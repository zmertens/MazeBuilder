# Contributing

Maze Builder is open source under the MIT License.

Please make an issue or pull request (PR) summarizing the changes and improvements.

For examples, visit the the [GitHUb PRs page](https://github.com/zmertens/MazeBuilder/pulls).

In the PR summary, provide some example code showing how the mazes are being used and displayed.

## Getting Started

Adding a new maze algorithm as a script is a good place to start contributing and experimenting.

  1. **Add the Algorithm Script**: Add a script implementing the algorithm under `scripts`.
  2. **Write a Test**: Add a Catch2 test to the tests under `tests`.
  3. **Ensure Consistency**: Ensure that the script's output and the test's output match the exepcted values.

## Need Help?

If you have questions or need help, feel free to reach out by starting a discussion on the [Discussions](https://github.com/zmertens/MazeBuilder/discussions).

See the [Maze Builder docs](https://zmertens.github.io/mazebuilder.github.io/index.html) for detailed information on the API and classes.



## Releasing

1. Bump `MAZE_BUILDER_VERSION` in the root `CMakeLists.txt` and merge to `master`.
2. Push a matching tag, e.g. `git tag v<MAZE_BUILDER_VERSION> && git push origin v<MAZE_BUILDER_VERSION>`.
3. CI verifies the tag matches the CMake version, reruns all jobs, packages with CPack, and publishes the GitHub release.
