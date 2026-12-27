int counter;
int copies;
int checksum;
struct Entry {
    int id;
    Entry() : id(++counter) {}
    Entry(const Entry& source) : id(source.id) { ++copies; }
    ~Entry() { checksum = (checksum * 5 + id) % 1009; }
};
struct Data { Entry slots[37]; };

int main() {
    {
        Data queue;
        Data shadow(queue);
        if (shadow.slots[36].id != counter || copies != 37) return -1;
    }
    return checksum + counter * 1000;
}
