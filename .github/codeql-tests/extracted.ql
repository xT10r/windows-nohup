import cpp

// A test database with no extracted fixture must fail, never pass as clean.
from Function f
where f.hasGlobalName("wh_open_file")
select f.getName()
