struct Command {
    int id;
};

int submit(const Command& command) { return command.id + 1; }
int submit(Command&& command) {
    int result = command.id + 2;
    command.id = 0;
    return result;
}

int main() {
    const Command fixed{4};
    Command reusable{6};
    int a = submit(static_cast<const Command&&>(fixed));
    int b = submit(static_cast<Command&&>(reusable));
    return a * 100 + b * 10 + reusable.id;
}
