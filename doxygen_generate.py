Import("env")
import subprocess

def generate_docs(source, target, env):
    subprocess.run(["doxygen", "doxyfile"],
                   cwd=env.subst("$PROJECT_DIR"), check=True)

env.AddCustomTarget(
    name="docs", dependencies=None, actions=[generate_docs],
    title="Generate Doxygen", description="Generate API documentation"
)
# Optional: also generate after firmware linking.
# env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", generate_docs)