#include "dummy_generator/dummy_generator.hpp"
#include "ui/app.hpp"

int main() {
    GeneratorConfig cfg;
    cfg.sample_count     = 5;
    cfg.order_count      = 10;
    cfg.production_count = 8;
    cfg.output_dir       = ".";
    generate_dummy_data(cfg);

    App app({"./samples.json", "./orders.json", "./productions.json"});
    app.run();

    return 0;
}
