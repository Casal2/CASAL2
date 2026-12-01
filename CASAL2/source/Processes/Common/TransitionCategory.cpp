/**
 * @file TransitionCategory.cpp
 * @author  Scott Rasmussen (scott.rasmussen@zaita.com)
 * @version 1.0
 * @date 21/12/2012
 * @section LICENSE
 *
 * Copyright Casal2 Project 2024 - https://github.com/Casal2/
 *
 * $Date: 2008-03-04 16:33:32 +1300 (Tue, 04 Mar 2008) $
 */

// Headers
#include "TransitionCategory.h"
#include "../../Model/Model.h"

#include "Categories/Categories.h"
#include "Selectivities/Manager.h"

// Namespaces
namespace niwa::processes::common {

/**
 * Default constructor
 */
TransitionCategory::TransitionCategory(shared_ptr<Model> model) : Process(model), from_partition_(model), to_partition_(model) {
  LOG_TRACE();

  // clang-format off
  parameters_.Bind<string>(PARAM_FROM, &from_category_names_, "The categories to transition from")
    ->flag_is_category();
  parameters_.Bind<string>(PARAM_TO, &to_category_names_, "The categories to transition to")
    ->flag_is_category();
  parameters_.Bind<Double>(PARAM_PROPORTIONS, &proportions_, "The proportions to transition for each category");
  parameters_.Bind<string>(PARAM_SELECTIVITIES, &selectivity_names_, "The selectivities to apply to each proportion");
  parameters_.Bind<bool>(PARAM_INCLUDE_IN_MORTALITY_BLOCK, &process_is_in_mortality_block_, "Is the process is in the mortality block")
    ->set_default_value(false);
  // clang-format on

  // reference is to-category label
  RegisterAsAddressable(PARAM_PROPORTIONS, &proportions_by_category_);

  // this is changed in validate if process_is_in_mortality_block_ = true
  process_type_        = ProcessType::kTransition;
  partition_structure_ = PartitionType::kAge | PartitionType::kLength;
}

/**
 * Validate the Transition process
 *
 * - Check for the required parameters
 * - Assign variables from the parameters
 * - Verify the categories are real
 * - If proportions or selectivities only has one element specified
 *   then add more elements until they match number of categories
 * - Verify vector lengths are all the same
 * - Verify categories From->To have matching age ranges
 * - Check all proportions are between 0.0 and 1.0
 */
void TransitionCategory::DoValidate() {
  LOG_TRACE();
  process_type_ = process_is_in_mortality_block_ ? ProcessType::kMortality : process_type_;

  parameters_.ValidateVector(PARAM_FROM)->SameNumberOfElementsAs(PARAM_TO)->IsUniqueFrom(PARAM_TO);
  parameters_.ValidateVector(PARAM_SELECTIVITIES)->ExpandToSameNumberOfElementsAs(PARAM_FROM)->SameNumberOfElementsAs(PARAM_FROM);
  parameters_.ValidateVector(PARAM_PROPORTIONS)->ExpandToSameNumberOfElementsAs(PARAM_FROM)->SameNumberOfElementsAs(PARAM_FROM)->GreaterThanOrEqualTo(0.0)->LessThanOrEqualTo(1.0);

  proportions_by_category_ = utilities::OrderedMap<string, Double>::create(to_category_names_, proportions_);

  //  // Validate Categories
  auto categories = model()->categories();

  if (process_profile_ == ProcessProfile::kAge) {
    // Validate that each from and to category have the same age range.
    for (unsigned i = 0; i < from_category_names_.size(); ++i) {
      if (categories->min_age(from_category_names_[i]) != categories->min_age(to_category_names_[i])) {
        LOG_ERROR_P(PARAM_FROM) << ": 'from' category " << from_category_names_[i] << " does not"
                                << " have the same age range as the 'to' category " << to_category_names_[i];
      }

      if (categories->max_age(from_category_names_[i]) != categories->max_age(to_category_names_[i])) {
        LOG_ERROR_P(PARAM_FROM) << ": 'from' category " << from_category_names_[i] << " does not"
                                << " have the same age range as the 'to' category " << to_category_names_[i];
      }
    }
  }
}

/**
 * Build any runtime relationships this class needs.
 *
 * - Build the partition accessors
 * - Verify the selectivities are valid
 * - Get pointers to the selectivities
 */
void TransitionCategory::DoBuild() {
  LOG_TRACE();

  from_partition_.Init(from_category_names_);
  to_partition_.Init(to_category_names_);

  for (string label : selectivity_names_) {
    Selectivity* selectivity = model()->managers()->selectivity()->GetSelectivity(label);
    if (!selectivity)
      LOG_ERROR_P(PARAM_SELECTIVITIES) << ": Selectivity label " << label << " was not found.";
    selectivities_.push_back(selectivity);
  }

  if (from_partition_.size() != to_partition_.size()) {
    LOG_FATAL() << "The list of categories for the transition category process are not of equal size in year " << model()->current_year() << ". Number of 'From' "
                << from_partition_.size() << " and 'To' " << to_partition_.size() << " categories to transition between";
  }

  abundance_to_move_categories_.resize(from_category_names_.size());
  unsigned num_bins = (process_profile_ == ProcessProfile::kAge) ? model()->age_spread() : model()->get_number_of_length_bins();
  for (unsigned i = 0; i < from_category_names_.size(); i++) {
    abundance_to_move_categories_[i].resize(num_bins, 0.0);
  }

  if (process_profile_ == ProcessProfile::kAge) {
    min_age_ = model()->min_age();
  }
}

/**
 * Execute the maturation rate process.
 */
void TransitionCategory::DoExecute() {
  LOG_TRACE();

  auto from_iter = from_partition_.begin();
  auto to_iter   = to_partition_.begin();
  LOG_FINE() << "from_partition_.size(): " << from_partition_.size() << "; to_partition_.size(): " << to_partition_.size();

  // calculate before we take it. a category can be in multiple 'froms'
  for (unsigned i = 0; from_iter != from_partition_.end() && to_iter != to_partition_.end(); ++from_iter, ++to_iter, ++i) {
    LOG_FINEST() << "category = " << (*from_iter)->name_ << " to category = " << (*to_iter)->name_ << " i = " << i << " prop = " << proportions_by_category_[(*to_iter)->name_];
    fill(abundance_to_move_categories_[i].begin(), abundance_to_move_categories_[i].end(), 0.0);
    for (unsigned offset = 0; offset < (*from_iter)->data_.size(); ++offset) {
      Double selectivity_value
          = (process_profile_ == ProcessProfile::kAge) ? selectivities_[i]->GetAgeResult(min_age_ + offset, (*from_iter)->age_length_) : selectivities_[i]->GetLengthResult(offset);
      abundance_to_move_categories_[i][offset] = proportions_by_category_[(*to_iter)->name_] * selectivity_value * (*from_iter)->data_[offset];
    }
  }
  from_iter = from_partition_.begin();
  to_iter   = to_partition_.begin();
  // now we move it
  for (unsigned i = 0; from_iter != from_partition_.end() && to_iter != to_partition_.end(); ++from_iter, ++to_iter, ++i) {
    LOG_FINEST() << "category = " << (*from_iter)->name_ << " to category = " << (*to_iter)->name_ << " i = " << i << " prop = " << proportions_by_category_[(*to_iter)->name_];
    for (unsigned offset = 0; offset < (*from_iter)->data_.size(); ++offset) {
      LOG_FINEST() << "before = " << (*from_iter)->data_[offset];
      (*from_iter)->data_[offset] -= abundance_to_move_categories_[i][offset];
      (*to_iter)->data_[offset] += abundance_to_move_categories_[i][offset];
      LOG_FINEST() << "age/length-ndx: " << offset << " Moving " << abundance_to_move_categories_[i][offset] << " out of " << (*from_iter)->data_[offset] << " to "
                   << (*to_iter)->data_[offset];
      if ((*from_iter)->data_[offset] < 0.0 && model()->FlagInvalidEvaluation("the movement rates caused a negative partition in process " + label_))
        (*from_iter)->data_[offset] = 0.0;  // the evaluation is invalid; a safe value lets the iteration complete
      else if ((*from_iter)->data_[offset] < 0.0)
        LOG_FATAL() << "TransitionCategory rate caused a negative partition if ((*from_iter)->data_[offset] < 0.0) ";
    }
  }
  proportions_by_year_[model()->current_year()] = proportions_by_category_;
}

/**
 * Reset the maturation rates
 */
void TransitionCategory::DoReset() {
  // reset proportions based on map
  // Estimating proportions_by_category_ but process report reports proportions_
  for (unsigned i = 0; i < to_category_names_.size(); ++i) {
    proportions_[i] = proportions_by_category_[to_category_names_[i]];
  }
}

void TransitionCategory::FillReportCache(ostringstream& cache) {
  // print proportions by year and category
  cache << "values_by_year " << REPORT_R_DATAFRAME << REPORT_EOL;
  cache << "year ";
  for (auto category_iter : proportions_by_category_) cache << category_iter.first << " ";
  cache << REPORT_EOL;
  for (auto year_iter : proportions_by_year_) {
    cache << year_iter.first << " ";
    for (auto category_iter : year_iter.second) {
      cache << category_iter.second << " ";
    }
    cache << REPORT_EOL;
  }
}

}  // namespace niwa::processes::common
